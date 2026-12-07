#include "treemapwidget.h"

#include "services/fileoperation.h"

#include <QContextMenuEvent>
#include <QDir>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

using fm::diskusage::Node;

namespace {
constexpr int kMaxDepth = 2;
constexpr int kHeader = 16;      // label strip on top of folders
constexpr int kMaxChildren = 400; // the rest are too small to see anyway
} // namespace

TreemapWidget::TreemapWidget(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumSize(300, 200);
}

void TreemapWidget::setNode(Node *node)
{
    m_node = node;
    relayout();
}

void TreemapWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    relayout();
}

void TreemapWidget::relayout()
{
    m_items.clear();
    m_hover = nullptr;
    if (m_node)
        layoutChildren(m_node, QRectF(rect()).adjusted(1, 1, -1, -1), 0, -1);
    update();
}

void TreemapWidget::layoutChildren(Node *node, const QRectF &area, int depth, int colorIndex)
{
    if (area.width() < 3 || area.height() < 3 || node->children.empty())
        return;
    QList<qint64> sizes;
    const int n = int(qMin<size_t>(node->children.size(), kMaxChildren));
    for (int i = 0; i < n; ++i)
        sizes << node->children.at(i)->size;
    const QList<QRectF> rects = fm::diskusage::squarify(sizes, area);
    for (int i = 0; i < n; ++i) {
        const QRectF &r = rects.at(i);
        if (r.width() < 1 || r.height() < 1)
            continue;
        Node *child = node->children.at(i).get();
        const int color = depth == 0 ? i : colorIndex;
        m_items.append({r, child, depth, color});
        if (child->isDir && depth + 1 < kMaxDepth && r.width() > 40 && r.height() > 40)
            layoutChildren(child, r.adjusted(2, kHeader, -2, -2), depth + 1, color);
    }
}

QColor TreemapWidget::colorFor(const Item &item) const
{
    static const int hues[] = {210, 30, 120, 280, 0, 180, 60, 330, 250, 90};
    const int hue = hues[qMax(0, item.colorIndex) % 10];
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const int sat = item.node->isDir ? 110 : 150;
    int light = (dark ? 95 : 175) + (item.depth * (dark ? 25 : 30));
    if (&item == m_hover)
        light += dark ? 30 : 20;
    return QColor::fromHsl(hue, sat, qMin(light, 235));
}

void TreemapWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), palette().color(QPalette::Base));
    if (!m_node) {
        p.drawText(rect(), Qt::AlignCenter, tr("No data"));
        return;
    }
    if (m_node->size == 0) {
        p.drawText(rect(), Qt::AlignCenter, tr("This folder is empty"));
        return;
    }
    const QColor border = palette().color(QPalette::Window).darker(140);
    QFont small = font();
    small.setPointSizeF(small.pointSizeF() * 0.85);
    p.setFont(small);
    const QFontMetrics fm(small);
    for (const Item &item : std::as_const(m_items)) {
        const QColor fill = colorFor(item);
        p.fillRect(item.rect, fill);
        p.setPen(border);
        p.drawRect(item.rect);
        const QRectF textRect = item.rect.adjusted(3, 1, -3, -1);
        if (textRect.width() < 30 || textRect.height() < fm.height())
            continue;
        p.setPen(fill.lightness() > 140 ? Qt::black : Qt::white);
        const bool hasChildrenDrawn = item.node->isDir && item.depth + 1 < kMaxDepth && item.rect.width() > 40
            && item.rect.height() > 40;
        const QString label = QStringLiteral("%1  %2").arg(item.node->name, fm::formatBytes(item.node->size));
        const QString shown = fm.elidedText(label, Qt::ElideMiddle, int(textRect.width()));
        if (hasChildrenDrawn)
            p.drawText(textRect.adjusted(0, 0, 0, -(textRect.height() - kHeader + 2)), Qt::AlignLeft | Qt::AlignVCenter, shown);
        else
            p.drawText(textRect, Qt::AlignCenter | Qt::TextWordWrap, shown);
    }
}

const TreemapWidget::Item *TreemapWidget::itemAt(const QPointF &pos) const
{
    const Item *found = nullptr;
    for (const Item &item : m_items)
        if (item.rect.contains(pos))
            found = &item; // later items are nested deeper
    return found;
}

void TreemapWidget::mouseMoveEvent(QMouseEvent *event)
{
    const Item *item = itemAt(event->position());
    if (item != m_hover) {
        m_hover = item;
        update();
    }
    if (item) {
        const double pct = m_node->size > 0 ? 100.0 * double(item->node->size) / double(m_node->size) : 0;
        QString tip = QStringLiteral("<b>%1</b><br>%2 · %3 %")
                          .arg(QDir::toNativeSeparators(item->node->path).toHtmlEscaped(),
                               fm::formatBytes(item->node->size), QString::number(pct, 'f', 1));
        if (item->node->isDir)
            tip += tr("<br>%L1 files · click to zoom in").arg(item->node->fileCount);
        QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    } else {
        QToolTip::hideText();
    }
}

void TreemapWidget::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    m_hover = nullptr;
    update();
}

void TreemapWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const Item *item = itemAt(event->position());
    if (!item)
        return;
    // Zoom into the clicked folder (or the folder containing the clicked file).
    Node *target = item->node->isDir ? item->node : item->node->parent;
    if (target && target != m_node)
        emit zoomRequested(target);
}

void TreemapWidget::contextMenuEvent(QContextMenuEvent *event)
{
    const Item *item = itemAt(event->pos());
    if (!item)
        return;
    const QString path = item->node->path;
    const bool isDir = item->node->isDir;
    QMenu menu(this);
    menu.addAction(isDir ? tr("Open Folder") : tr("Open"), this, [this, path] { emit openRequested(path); });
    menu.addAction(tr("Show in File Manager"), this, [this, path] { emit revealRequested(path); });
    menu.exec(event->globalPos());
}
