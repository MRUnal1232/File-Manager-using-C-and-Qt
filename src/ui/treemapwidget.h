#pragma once

#include "diskusage/diskanalyzer.h"

#include <QWidget>

// Draws a squarified treemap of a disk-usage tree, two levels deep. Click a
// folder to zoom into it; right-click for actions.
class TreemapWidget : public QWidget
{
    Q_OBJECT
public:
    explicit TreemapWidget(QWidget *parent = nullptr);

    void setNode(fm::diskusage::Node *node); // not owned
    fm::diskusage::Node *node() const { return m_node; }

signals:
    void zoomRequested(fm::diskusage::Node *node);
    void openRequested(const QString &path);
    void revealRequested(const QString &path);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    struct Item
    {
        QRectF rect;
        fm::diskusage::Node *node;
        int depth;
        int colorIndex;
    };
    void relayout();
    void layoutChildren(fm::diskusage::Node *node, const QRectF &rect, int depth, int colorIndex);
    const Item *itemAt(const QPointF &pos) const;
    QColor colorFor(const Item &item) const;

    fm::diskusage::Node *m_node = nullptr;
    QList<Item> m_items;
    const Item *m_hover = nullptr;
};
