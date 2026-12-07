#include "duplicatesdialog.h"

#include "services/fileopsservice.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

using namespace fm;
using namespace fm::duplicates;

namespace {
constexpr int kPathRole = Qt::UserRole + 1;
constexpr int kSizeRole = Qt::UserRole + 2;
} // namespace

DuplicatesDialog::DuplicatesDialog(FileOpsService *ops, const QString &folder, QWidget *parent)
    : QDialog(parent)
    , m_ops(ops)
    , m_folder(new QLineEdit(QDir::toNativeSeparators(folder)))
    , m_minSizeKb(new QSpinBox)
    , m_hidden(new QCheckBox(tr("Include hidden files")))
    , m_scanButton(new QPushButton(tr("Scan")))
    , m_status(new QLabel)
    , m_tree(new QTreeWidget)
    , m_summary(new QLabel)
    , m_trashButton(new QPushButton(tr("Move Checked to Trash")))
    , m_linkButton(new QPushButton(tr("Replace Checked with Hard Links…")))
{
    setWindowTitle(tr("Find Duplicate Files"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(950, 620);

    auto *browse = new QToolButton;
    browse->setText(QStringLiteral("…"));
    connect(browse, &QToolButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Folder to scan"),
                                                              QDir::fromNativeSeparators(m_folder->text()));
        if (!dir.isEmpty())
            m_folder->setText(QDir::toNativeSeparators(dir));
    });
    m_minSizeKb->setRange(0, 10 * 1024 * 1024);
    m_minSizeKb->setValue(1);
    m_minSizeKb->setSuffix(tr(" KB"));
    m_minSizeKb->setToolTip(tr("Ignore files smaller than this"));

    auto *top = new QHBoxLayout;
    top->addWidget(new QLabel(tr("Folder:")));
    top->addWidget(m_folder, 1);
    top->addWidget(browse);
    top->addWidget(new QLabel(tr("Min size:")));
    top->addWidget(m_minSizeKb);
    top->addWidget(m_hidden);
    top->addWidget(m_scanButton);

    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({tr("File"), tr("Size"), tr("Modified")});
    m_tree->header()->resizeSection(0, 560);
    m_tree->setUniformRowHeights(true);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);

    auto *select = new QPushButton(tr("Select"));
    auto *selectMenu = new QMenu(select);
    selectMenu->addAction(tr("All but the newest in each group"), this, [this] { autoSelect(true); });
    selectMenu->addAction(tr("All but the oldest in each group"), this, [this] { autoSelect(false); });
    selectMenu->addAction(tr("None"), this, [this] {
        for (int g = 0; g < m_tree->topLevelItemCount(); ++g)
            for (int i = 0; i < m_tree->topLevelItem(g)->childCount(); ++i)
                m_tree->topLevelItem(g)->child(i)->setCheckState(0, Qt::Unchecked);
    });
    select->setMenu(selectMenu);

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(select);
    bottom->addWidget(m_summary, 1);
    bottom->addWidget(m_linkButton);
    bottom->addWidget(m_trashButton);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(m_status);
    layout->addWidget(m_tree, 1);
    layout->addLayout(bottom);

    connect(m_scanButton, &QPushButton::clicked, this, [this] {
        if (m_cancel && !*m_cancel && !m_scanButton->text().compare(tr("Stop"))) {
            *m_cancel = true;
            return;
        }
        startScan();
    });
    connect(m_tree, &QTreeWidget::itemChanged, this, &DuplicatesDialog::updateSummary);
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
        const QString path = item->data(0, kPathRole).toString();
        if (!path.isEmpty())
            emit revealRequested(path);
    });
    connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QTreeWidgetItem *item = m_tree->itemAt(pos);
        const QString path = item ? item->data(0, kPathRole).toString() : QString();
        if (path.isEmpty())
            return;
        QMenu menu(this);
        menu.addAction(tr("Show in File Manager"), this, [this, path] { emit revealRequested(path); });
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
    });
    connect(m_trashButton, &QPushButton::clicked, this, &DuplicatesDialog::trashChecked);
    connect(m_linkButton, &QPushButton::clicked, this, &DuplicatesDialog::hardLinkChecked);
    updateSummary();
}

DuplicatesDialog::~DuplicatesDialog()
{
    if (m_cancel)
        *m_cancel = true;
}

void DuplicatesDialog::startScan()
{
    const QString folder = QDir::fromNativeSeparators(m_folder->text().trimmed());
    if (!QFileInfo(folder).isDir()) {
        m_status->setText(tr("That folder does not exist."));
        return;
    }
    if (m_cancel)
        *m_cancel = true;
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_tree->clear();
    m_scanButton->setText(tr("Stop"));
    m_status->setText(tr("Scanning…"));

    Options options;
    options.minSize = qMax<qint64>(1, qint64(m_minSizeKb->value()) * 1024);
    options.includeHidden = m_hidden->isChecked();
    auto cancel = m_cancel;
    QPointer<DuplicatesDialog> self(this);

    auto *watcher = new QFutureWatcher<QList<DuplicateGroup>>(this);
    connect(watcher, &QFutureWatcher<QList<DuplicateGroup>>::finished, this, [this, watcher, cancel] {
        watcher->deleteLater();
        if (cancel != m_cancel)
            return;
        m_scanButton->setText(tr("Scan"));
        if (*cancel) {
            m_status->setText(tr("Scan stopped."));
            return;
        }
        showGroups(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([folder, options, cancel, self] {
        return findDuplicates({folder}, options, cancel.get(), [self](const Progress &p) {
            QString text;
            switch (p.stage) {
            case Progress::Scanning:
                text = tr("Listing files… %L1 seen").arg(p.filesSeen);
                break;
            case Progress::PartialHash:
            case Progress::FullHash:
                text = tr("Comparing contents… %L1 of %L2 candidates — %3")
                           .arg(p.hashed)
                           .arg(p.candidates)
                           .arg(QDir::toNativeSeparators(p.current));
                break;
            case Progress::Done:
                text = tr("%L1 files checked").arg(p.filesSeen);
                break;
            }
            QMetaObject::invokeMethod(qApp, [self, text] {
                if (self)
                    self->m_status->setText(text);
            }, Qt::QueuedConnection);
        });
    }));
}

void DuplicatesDialog::showGroups(const QList<DuplicateGroup> &groups)
{
    const QSignalBlocker block(m_tree);
    m_tree->clear();
    const QLocale locale;
    qint64 wasted = 0;
    for (const DuplicateGroup &g : groups) {
        wasted += g.wastedBytes();
        auto *group = new QTreeWidgetItem(m_tree);
        group->setText(0, tr("%1 copies · %2 each · %3 reclaimable")
                              .arg(g.paths.size())
                              .arg(formatBytes(g.size), formatBytes(g.wastedBytes())));
        QFont f = group->font(0);
        f.setBold(true);
        group->setFont(0, f);
        group->setFirstColumnSpanned(true);
        for (const QString &path : g.paths) {
            const QFileInfo fi(path);
            auto *item = new QTreeWidgetItem(group);
            item->setText(0, QDir::toNativeSeparators(path));
            item->setText(1, formatBytes(g.size));
            item->setText(2, locale.toString(fi.lastModified(), QLocale::ShortFormat));
            item->setData(0, kPathRole, path);
            item->setData(0, kSizeRole, g.size);
            item->setData(2, kSizeRole, fi.lastModified().toMSecsSinceEpoch());
            item->setCheckState(0, Qt::Unchecked);
        }
        group->setExpanded(true);
    }
    m_status->setText(groups.isEmpty() ? tr("No duplicates found.")
                                       : tr("%n group(s) of duplicates · %1 could be reclaimed", nullptr,
                                            int(groups.size()))
                                             .arg(formatBytes(wasted)));
    if (!groups.isEmpty())
        autoSelect(true);
    updateSummary();
}

void DuplicatesDialog::autoSelect(bool keepNewest)
{
    {
        const QSignalBlocker block(m_tree);
        for (int g = 0; g < m_tree->topLevelItemCount(); ++g) {
            QTreeWidgetItem *group = m_tree->topLevelItem(g);
            int keep = 0;
            for (int i = 1; i < group->childCount(); ++i) {
                const qint64 t = group->child(i)->data(2, kSizeRole).toLongLong();
                const qint64 best = group->child(keep)->data(2, kSizeRole).toLongLong();
                if (keepNewest ? t > best : t < best)
                    keep = i;
            }
            for (int i = 0; i < group->childCount(); ++i)
                group->child(i)->setCheckState(0, i == keep ? Qt::Unchecked : Qt::Checked);
        }
    }
    updateSummary();
}

QStringList DuplicatesDialog::checkedPaths() const
{
    QStringList paths;
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g)
        for (int i = 0; i < m_tree->topLevelItem(g)->childCount(); ++i)
            if (m_tree->topLevelItem(g)->child(i)->checkState(0) == Qt::Checked)
                paths << m_tree->topLevelItem(g)->child(i)->data(0, kPathRole).toString();
    return paths;
}

void DuplicatesDialog::updateSummary()
{
    qint64 bytes = 0;
    int count = 0;
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g)
        for (int i = 0; i < m_tree->topLevelItem(g)->childCount(); ++i)
            if (m_tree->topLevelItem(g)->child(i)->checkState(0) == Qt::Checked) {
                bytes += m_tree->topLevelItem(g)->child(i)->data(0, kSizeRole).toLongLong();
                ++count;
            }
    m_summary->setText(count ? tr("%n file(s) checked · %1", nullptr, count).arg(formatBytes(bytes)) : QString());
    m_trashButton->setEnabled(count > 0);
    m_linkButton->setEnabled(count > 0);
}

bool DuplicatesDialog::confirmNoGroupFullyChecked()
{
    int full = 0;
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g) {
        QTreeWidgetItem *group = m_tree->topLevelItem(g);
        bool all = group->childCount() > 0;
        for (int i = 0; i < group->childCount(); ++i)
            all = all && group->child(i)->checkState(0) == Qt::Checked;
        full += all ? 1 : 0;
    }
    if (full == 0)
        return true;
    return QMessageBox::warning(this, tr("Every copy selected"),
                                tr("In %n group(s) every copy is checked, so no copy would be kept. Continue?",
                                   nullptr, full),
                                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
        == QMessageBox::Yes;
}

void DuplicatesDialog::trashChecked()
{
    const QStringList paths = checkedPaths();
    if (paths.isEmpty() || !confirmNoGroupFullyChecked())
        return;
    m_ops->moveToTrash(paths); // undoable with Ctrl+Z in the main window
    // Remove handled rows; drop groups that no longer have duplicates.
    const QSignalBlocker block(m_tree);
    for (int g = m_tree->topLevelItemCount() - 1; g >= 0; --g) {
        QTreeWidgetItem *group = m_tree->topLevelItem(g);
        for (int i = group->childCount() - 1; i >= 0; --i)
            if (group->child(i)->checkState(0) == Qt::Checked)
                delete group->takeChild(i);
        if (group->childCount() < 2)
            delete m_tree->takeTopLevelItem(g);
    }
    m_status->setText(tr("Moved %n file(s) to the Trash. Undo with Ctrl+Z in the main window.", nullptr,
                         int(paths.size())));
    updateSummary();
}

void DuplicatesDialog::hardLinkChecked()
{
    if (QMessageBox::question(this, tr("Replace with hard links"),
                              tr("Each checked file will be replaced by a hard link to an unchecked copy in the "
                                 "same group. The files keep their names and locations but share one copy on "
                                 "disk, so editing one changes all of them. This cannot be undone. Continue?"))
        != QMessageBox::Yes)
        return;

    int done = 0;
    QStringList errors;
    const QSignalBlocker block(m_tree);
    for (int g = m_tree->topLevelItemCount() - 1; g >= 0; --g) {
        QTreeWidgetItem *group = m_tree->topLevelItem(g);
        QString keeper;
        for (int i = 0; i < group->childCount() && keeper.isEmpty(); ++i)
            if (group->child(i)->checkState(0) != Qt::Checked)
                keeper = group->child(i)->data(0, kPathRole).toString();
        if (keeper.isEmpty())
            continue; // every copy checked: nothing to link to
        for (int i = group->childCount() - 1; i >= 0; --i) {
            QTreeWidgetItem *item = group->child(i);
            if (item->checkState(0) != Qt::Checked)
                continue;
            QString error;
            if (replaceWithHardLink(keeper, item->data(0, kPathRole).toString(), &error)) {
                ++done;
                delete group->takeChild(i);
            } else {
                errors << QStringLiteral("%1: %2").arg(item->text(0), error);
            }
        }
        if (group->childCount() < 2)
            delete m_tree->takeTopLevelItem(g);
    }
    m_status->setText(tr("Replaced %n file(s) with hard links.", nullptr, done));
    if (!errors.isEmpty())
        QMessageBox::warning(this, tr("Some files were not linked"), errors.mid(0, 15).join(QLatin1Char('\n')));
    updateSummary();
}
