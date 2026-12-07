#include "searchpanel.h"

#include "services/fileoperation.h"

#include <QCheckBox>
#include <QDir>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace fm::search;

namespace {
constexpr int kPathRole = Qt::UserRole + 1;
constexpr int kSortRole = Qt::UserRole + 2;

// Sorts size/date columns by value, not by their display text.
class ResultItem : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override
    {
        const int col = treeWidget() ? treeWidget()->sortColumn() : 0;
        const QVariant a = data(col, kSortRole), b = other.data(col, kSortRole);
        if (a.isValid() && b.isValid())
            return a.toLongLong() < b.toLongLong();
        return text(col).compare(other.text(col), Qt::CaseInsensitive) < 0;
    }
};
} // namespace

SearchPanel::SearchPanel(SearchService *service, QWidget *parent)
    : QWidget(parent)
    , m_service(service)
    , m_query(new QLineEdit)
    , m_onlyHere(new QCheckBox(tr("Only in current folder")))
    , m_indexButton(new QToolButton)
    , m_rootsMenu(new QMenu(this))
    , m_results(new QTreeWidget)
    , m_status(new QLabel)
    , m_debounce(new QTimer(this))
{
    m_query->setPlaceholderText(tr("Search indexed folders, e.g.  report size:>100MB type:pdf modified:7d"));
    m_query->setClearButtonEnabled(true);
    m_query->setToolTip(tr("<b>Search syntax</b><br>"
                           "words — all must be in the name; \"exact phrase\"<br>"
                           "size:&gt;100MB &nbsp; size:&lt;1k &nbsp; size:1MB..2GB<br>"
                           "type:pdf &nbsp; type:image|video|audio|document|archive|code|folder<br>"
                           "ext:cpp,h<br>"
                           "modified:7d &nbsp; 2w &nbsp; 3m &nbsp; 1y &nbsp; modified:&gt;2026-01-31<br>"
                           "in:C:/Users/me/Projects"));
    m_indexButton->setText(tr("Index"));
    m_indexButton->setPopupMode(QToolButton::InstantPopup);
    m_indexButton->setMenu(m_rootsMenu);
    m_indexButton->setToolButtonStyle(Qt::ToolButtonTextOnly);

    m_results->setColumnCount(4);
    m_results->setHeaderLabels({tr("Name"), tr("Folder"), tr("Size"), tr("Modified")});
    m_results->setRootIsDecorated(false);
    m_results->setUniformRowHeights(true);
    m_results->setSortingEnabled(true);
    m_results->setAlternatingRowColors(true);
    m_results->header()->resizeSection(0, 260);
    m_results->header()->resizeSection(1, 380);
    m_results->setContextMenuPolicy(Qt::CustomContextMenu);

    auto *top = new QHBoxLayout;
    top->addWidget(m_query, 1);
    top->addWidget(m_onlyHere);
    top->addWidget(m_indexButton);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->addLayout(top);
    layout->addWidget(m_results, 1);
    layout->addWidget(m_status);

    m_debounce->setSingleShot(true);
    m_debounce->setInterval(180);
    connect(m_debounce, &QTimer::timeout, this, &SearchPanel::runQuery);
    connect(m_query, &QLineEdit::textChanged, m_debounce, qOverload<>(&QTimer::start));
    connect(m_query, &QLineEdit::returnPressed, this, &SearchPanel::runQuery);
    connect(m_onlyHere, &QCheckBox::toggled, this, &SearchPanel::runQuery);
    connect(m_service, &SearchService::searchFinished, this, &SearchPanel::showResults);
    connect(m_results, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
        emit openRequested(item->data(0, kPathRole).toString());
    });
    connect(m_results, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QTreeWidgetItem *item = m_results->itemAt(pos);
        if (!item)
            return;
        const QString path = item->data(0, kPathRole).toString();
        QMenu menu(this);
        menu.addAction(tr("Open"), this, [this, path] { emit openRequested(path); });
        menu.addAction(tr("Show in Folder"), this, [this, path] { emit revealRequested(path); });
        menu.exec(m_results->viewport()->mapToGlobal(pos));
    });

    connect(m_rootsMenu, &QMenu::aboutToShow, this, &SearchPanel::updateRootsMenu);
    connect(m_service, &SearchService::rootsChanged, this, &SearchPanel::updateHint);
    connect(m_service, &SearchService::indexingStarted, this, [this](const QString &root) {
        m_indexStatus = tr("Indexing %1…").arg(QDir::toNativeSeparators(root));
        m_status->setText(m_indexStatus);
    });
    connect(m_service, &SearchService::indexingProgress, this, [this](qint64 n, const QString &) {
        m_status->setText(tr("Indexing… %L1 items").arg(n));
    });
    connect(m_service, &SearchService::indexingFinished, this,
            [this](const QString &root, qint64 n, qint64 ms, bool ok) {
                m_status->setText(ok ? tr("Indexed %L1 items in %2 in %3 s")
                                           .arg(n)
                                           .arg(QDir::toNativeSeparators(root))
                                           .arg(QLocale().toString(ms / 1000.0, 'f', 1))
                                     : tr("Indexing %1 stopped").arg(QDir::toNativeSeparators(root)));
                if (!m_query->text().trimmed().isEmpty())
                    runQuery();
            });
    updateHint();
}

void SearchPanel::focusQuery()
{
    m_query->setFocus();
    m_query->selectAll();
}

void SearchPanel::updateHint()
{
    if (m_service->roots().isEmpty() && !m_service->isIndexing())
        m_status->setText(tr("No folders are indexed yet. Use Index → Index Current Folder (or Home)."));
}

void SearchPanel::updateRootsMenu()
{
    m_rootsMenu->clear();
    m_rootsMenu->addAction(tr("Index Current Folder"), this, [this] {
        if (!m_currentFolder.isEmpty())
            m_service->addRoot(m_currentFolder);
    })->setEnabled(!m_currentFolder.isEmpty());
    m_rootsMenu->addAction(tr("Index Home Folder"), this, [this] { m_service->addRoot(QDir::homePath()); });
    m_rootsMenu->addAction(tr("Re-index All"), this, [this] { m_service->reindexAll(); })
        ->setEnabled(!m_service->roots().isEmpty());
    if (m_service->isIndexing())
        m_rootsMenu->addAction(tr("Stop Indexing"), this, [this] { m_service->cancelIndexing(); });
    const QStringList roots = m_service->roots();
    if (!roots.isEmpty()) {
        m_rootsMenu->addSection(tr("Indexed folders (click to remove)"));
        for (const QString &root : roots)
            m_rootsMenu->addAction(QDir::toNativeSeparators(root), this,
                                   [this, root] { m_service->removeRoot(root); });
    }
}

void SearchPanel::runQuery()
{
    m_debounce->stop();
    QString text = m_query->text().trimmed();
    if (text.isEmpty()) {
        m_results->clear();
        m_ticket = 0;
        updateHint();
        return;
    }
    if (m_onlyHere->isChecked() && !m_currentFolder.isEmpty())
        text += QStringLiteral(" \"in:%1\"").arg(m_currentFolder);
    m_ticket = m_service->search(text);
}

void SearchPanel::showResults(quint64 ticket, const QList<SearchResult> &results, qint64 ms,
                              const QStringList &errors)
{
    if (ticket != m_ticket)
        return;
    m_results->setSortingEnabled(false);
    m_results->clear();
    const QFileIconProvider icons;
    const QLocale locale;
    QList<QTreeWidgetItem *> items;
    items.reserve(results.size());
    for (const SearchResult &r : results) {
        auto *item = new ResultItem;
        item->setText(0, r.name);
        item->setIcon(0, r.isDir ? icons.icon(QFileIconProvider::Folder) : icons.icon(QFileInfo(r.name)));
        item->setData(0, kPathRole, r.path);
        item->setText(1, QDir::toNativeSeparators(QFileInfo(r.path).absolutePath()));
        item->setText(2, r.isDir ? QString() : fm::formatBytes(r.size));
        item->setData(2, kSortRole, r.isDir ? qint64(-1) : r.size);
        item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        item->setText(3, locale.toString(r.modified, QLocale::ShortFormat));
        item->setData(3, kSortRole, r.modified.toSecsSinceEpoch());
        item->setToolTip(0, QDir::toNativeSeparators(r.path));
        items << item;
    }
    m_results->addTopLevelItems(items);
    m_results->setSortingEnabled(true);
    m_results->header()->setSortIndicator(-1, Qt::AscendingOrder); // keep relevance order

    QString status = tr("%Ln result(s) in %1 ms", nullptr, int(results.size())).arg(ms);
    if (results.size() >= 1000)
        status += tr(" (showing the first 1000)");
    if (!errors.isEmpty())
        status += tr(" · not understood: %1").arg(errors.join(QStringLiteral(", ")));
    if (m_service->roots().isEmpty())
        status = tr("No folders are indexed yet. Use Index → Index Current Folder (or Home).");
    m_status->setText(status);
}
