#include "diskusagedialog.h"

#include "services/fileoperation.h"
#include "treemapwidget.h"

#include <QCoreApplication>
#include <QDir>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

using fm::diskusage::Node;

namespace {
constexpr int kNodeRole = Qt::UserRole + 1;
}

DiskUsageDialog::DiskUsageDialog(const QString &folder, QWidget *parent)
    : QDialog(parent)
    , m_folder(folder)
    , m_pathLabel(new QLabel)
    , m_status(new QLabel)
    , m_upButton(new QPushButton(tr("Up")))
    , m_rescanButton(new QPushButton(tr("Rescan")))
    , m_treemap(new TreemapWidget)
    , m_list(new QTreeWidget)
{
    setWindowTitle(tr("Disk Usage — %1").arg(QDir::toNativeSeparators(folder)));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(1000, 650);

    m_pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont bold = m_pathLabel->font();
    bold.setBold(true);
    m_pathLabel->setFont(bold);

    m_list->setColumnCount(3);
    m_list->setHeaderLabels({tr("Name"), tr("Size"), tr("%")});
    m_list->setRootIsDecorated(false);
    m_list->header()->resizeSection(0, 150);
    m_list->header()->resizeSection(1, 80);
    m_list->setMinimumWidth(280);

    auto *top = new QHBoxLayout;
    top->addWidget(m_upButton);
    top->addWidget(m_pathLabel, 1);
    top->addWidget(m_rescanButton);

    auto *split = new QSplitter;
    split->addWidget(m_treemap);
    split->addWidget(m_list);
    split->setStretchFactor(0, 1);
    split->setSizes({700, 300});

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(split, 1);
    layout->addWidget(m_status);

    connect(m_upButton, &QPushButton::clicked, this, [this] {
        if (m_treemap->node() && m_treemap->node()->parent)
            showNode(m_treemap->node()->parent);
    });
    connect(m_rescanButton, &QPushButton::clicked, this, &DiskUsageDialog::scan);
    connect(m_treemap, &TreemapWidget::zoomRequested, this, &DiskUsageDialog::showNode);
    connect(m_treemap, &TreemapWidget::openRequested, this, &DiskUsageDialog::openRequested);
    connect(m_treemap, &TreemapWidget::revealRequested, this, &DiskUsageDialog::revealRequested);
    connect(m_list, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
        auto *node = static_cast<Node *>(item->data(0, kNodeRole).value<void *>());
        if (node && node->isDir)
            showNode(node);
        else if (node)
            emit revealRequested(node->path);
    });

    scan();
}

DiskUsageDialog::~DiskUsageDialog()
{
    if (m_cancel)
        *m_cancel = true;
}

void DiskUsageDialog::scan()
{
    if (m_cancel)
        *m_cancel = true; // stop a previous scan
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_treemap->setNode(nullptr);
    m_list->clear();
    m_root.reset();
    m_rescanButton->setEnabled(false);
    m_upButton->setEnabled(false);
    m_pathLabel->setText(QDir::toNativeSeparators(m_folder));
    m_status->setText(tr("Scanning…"));

    const QString folder = m_folder;
    auto cancel = m_cancel;
    QPointer<DiskUsageDialog> self(this);
    auto *watcher = new QFutureWatcher<std::shared_ptr<Node>>(this);
    connect(watcher, &QFutureWatcher<std::shared_ptr<Node>>::finished, this, [this, watcher, cancel] {
        watcher->deleteLater();
        if (cancel != m_cancel)
            return;
        m_root = watcher->result();
        m_rescanButton->setEnabled(true);
        if (!m_root) {
            m_status->setText(tr("Scan cancelled"));
            return;
        }
        m_status->setText(tr("%1 in %L2 files").arg(fm::formatBytes(m_root->size)).arg(m_root->fileCount));
        showNode(m_root.get());
    });
    watcher->setFuture(QtConcurrent::run([folder, cancel, self]() -> std::shared_ptr<Node> {
        auto result = fm::diskusage::analyze(folder, cancel.get(), [self](qint64 files, qint64 bytes, const QString &dir) {
            QMetaObject::invokeMethod(qApp, [self, files, bytes, dir] {
                if (self)
                    self->m_status->setText(tr("Scanning… %L1 files, %2 — %3")
                                                .arg(files)
                                                .arg(fm::formatBytes(bytes), QDir::toNativeSeparators(dir)));
            }, Qt::QueuedConnection);
        });
        return std::shared_ptr<Node>(std::move(result));
    }));
}

void DiskUsageDialog::showNode(Node *node)
{
    if (!node)
        return;
    m_treemap->setNode(node);
    m_upButton->setEnabled(node->parent != nullptr);
    m_pathLabel->setText(tr("%1 — %2").arg(QDir::toNativeSeparators(node->path), fm::formatBytes(node->size)));

    m_list->clear();
    const int n = int(qMin<size_t>(node->children.size(), 200));
    for (int i = 0; i < n; ++i) {
        Node *child = node->children.at(i).get();
        auto *item = new QTreeWidgetItem(m_list);
        item->setText(0, child->isDir ? child->name + QLatin1Char('/') : child->name);
        item->setText(1, fm::formatBytes(child->size));
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        const double pct = node->size > 0 ? 100.0 * double(child->size) / double(node->size) : 0;
        item->setText(2, QString::number(pct, 'f', 1));
        item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        item->setData(0, kNodeRole, QVariant::fromValue(static_cast<void *>(child)));
        item->setToolTip(0, QDir::toNativeSeparators(child->path));
    }
}
