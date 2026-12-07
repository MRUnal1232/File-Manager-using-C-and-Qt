#include "searchservice.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

namespace fm::search {

namespace {
// Each watched folder costs an OS handle (inotify watch on Linux), so only
// the top levels of each root are watched; deeper changes are picked up by
// re-indexing and by refreshDirectory() after our own file operations.
constexpr int kMaxWatchedDirs = 2000;
constexpr int kWatchDepth = 3;
} // namespace

SearchService::SearchService(const QString &databasePath, QObject *parent)
    : QObject(parent)
    , m_dbPath(databasePath)
    , m_watcher(new QFileSystemWatcher(this))
    , m_refreshTimer(new QTimer(this))
{
    qRegisterMetaType<QList<fm::search::SearchResult>>();
    m_indexPool.setMaxThreadCount(1);
    m_searchPool.setMaxThreadCount(1);

    m_refreshTimer->setSingleShot(true);
    m_refreshTimer->setInterval(500); // coalesce bursts of change notifications
    connect(m_refreshTimer, &QTimer::timeout, this, &SearchService::flushPendingRefresh);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &SearchService::refreshDirectory);

    SearchIndex index(m_dbPath);
    m_roots = index.roots();
    for (const QString &root : std::as_const(m_roots))
        watchTree(root);
}

SearchService::~SearchService()
{
    m_cancel = true;
    m_indexPool.waitForDone();
    m_searchPool.waitForDone();
}

QString SearchService::defaultDatabasePath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("search-index.sqlite"));
}

void SearchService::addRoot(const QString &path)
{
    const QString root = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (!QFileInfo(root).isDir() || m_indexQueue.contains(root))
        return;
    m_indexQueue.append(root);
    startNextIndexJob();
}

void SearchService::reindexAll()
{
    for (const QString &root : std::as_const(m_roots))
        addRoot(root);
}

void SearchService::removeRoot(const QString &path)
{
    const QString root = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    m_indexQueue.removeAll(root);
    const QString db = m_dbPath;
    QThreadPool *pool = &m_indexPool;
    (void)QtConcurrent::run(pool, [db, root] { SearchIndex(db).removeRoot(root); });
    m_roots.removeAll(root);
    const QStringList watched = m_watcher->directories();
    for (const QString &d : watched)
        if (d == root || d.startsWith(root + QLatin1Char('/')))
            m_watcher->removePath(d);
    emit rootsChanged(m_roots);
}

void SearchService::cancelIndexing()
{
    m_indexQueue.clear();
    m_cancel = true;
}

void SearchService::startNextIndexJob()
{
    if (m_indexing || m_indexQueue.isEmpty())
        return;
    m_indexing = true;
    m_cancel = false;
    const QString root = m_indexQueue.takeFirst();
    emit indexingStarted(root);

    const QString db = m_dbPath;
    (void)QtConcurrent::run(&m_indexPool, [this, db, root] {
        QElapsedTimer timer;
        timer.start();
        SearchIndex index(db);
        const qint64 count = index.indexTree(root, &m_cancel, [this](qint64 n, const QString &dir) {
            emit indexingProgress(n, dir); // queued to the GUI thread
        });
        const qint64 ms = timer.elapsed();
        QMetaObject::invokeMethod(this, [this, root, count, ms] {
            m_indexing = false;
            const bool ok = count >= 0;
            if (ok && !m_roots.contains(root)) {
                m_roots.append(root);
                m_roots.sort();
                emit rootsChanged(m_roots);
            }
            if (ok)
                watchTree(root);
            emit indexingFinished(root, qMax<qint64>(0, count), ms, ok);
            startNextIndexJob();
        }, Qt::QueuedConnection);
    });
}

void SearchService::watchTree(const QString &root)
{
    QStringList dirs{root};
    QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    const int rootDepth = int(root.count(QLatin1Char('/')));
    while (it.hasNext() && m_watcher->directories().size() + dirs.size() < kMaxWatchedDirs) {
        const QString d = it.next();
        if (d.count(QLatin1Char('/')) - rootDepth <= kWatchDepth)
            dirs << d;
    }
    m_watcher->addPaths(dirs);
}

void SearchService::refreshDirectory(const QString &dir)
{
    // Only folders inside an indexed root matter.
    const QString clean = QDir::cleanPath(dir);
    for (const QString &root : std::as_const(m_roots)) {
        if (clean == root || clean.startsWith(root + QLatin1Char('/'))) {
            m_pendingRefresh.insert(clean);
            m_refreshTimer->start();
            return;
        }
    }
}

void SearchService::flushPendingRefresh()
{
    const QStringList dirs(m_pendingRefresh.begin(), m_pendingRefresh.end());
    m_pendingRefresh.clear();
    const QString db = m_dbPath;
    (void)QtConcurrent::run(&m_indexPool, [db, dirs] {
        SearchIndex index(db);
        for (const QString &d : dirs)
            index.refreshDirectory(d);
    });
    // Newly created sub-folders should be watched too.
    for (const QString &d : dirs)
        if (QFileInfo(d).isDir() && m_watcher->directories().size() < kMaxWatchedDirs)
            for (const QFileInfo &sub : QDir(d).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
                if (!m_watcher->directories().contains(sub.absoluteFilePath()))
                    m_watcher->addPath(sub.absoluteFilePath());
}

quint64 SearchService::search(const QString &text, int limit)
{
    const quint64 ticket = ++m_latestTicket;
    const QString db = m_dbPath;
    (void)QtConcurrent::run(&m_searchPool, [this, db, text, limit, ticket] {
        if (ticket != m_latestTicket)
            return; // a newer query was typed; skip this one
        QElapsedTimer timer;
        timer.start();
        const SearchQuery query = parseQuery(text);
        QList<SearchResult> results;
        {
            SearchIndex index(db);
            results = index.search(query, limit);
        }
        emit searchFinished(ticket, results, timer.elapsed(), query.errors);
    });
    return ticket;
}

} // namespace fm::search
