#include "searchindex.h"

#include <QAtomicInt>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace fm::search {

namespace {
QAtomicInt g_connectionCounter;

QString normalized(const QString &path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

QString childPrefix(const QString &dir)
{
    return dir.endsWith(QLatin1Char('/')) ? dir : dir + QLatin1Char('/');
}

// Escapes % and _ for LIKE ... ESCAPE '\'.
QString likeEscape(QString s)
{
    s.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    s.replace(QLatin1Char('%'), QLatin1String("\\%"));
    s.replace(QLatin1Char('_'), QLatin1String("\\_"));
    return s;
}
} // namespace

SearchIndex::SearchIndex(const QString &databasePath)
    : m_connection(QStringLiteral("fm-search-%1").arg(g_connectionCounter.fetchAndAddRelaxed(1)))
{
    QDir().mkpath(QFileInfo(databasePath).absolutePath());
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connection);
    db.setDatabaseName(databasePath);
    db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
    if (!db.open()) {
        m_error = db.lastError().text();
        return;
    }
#if !defined(Q_OS_WIN) && !defined(Q_OS_DARWIN)
    exec(QStringLiteral("PRAGMA case_sensitive_like=ON")); // paths are case-sensitive here
#endif
    m_open = exec(QStringLiteral("PRAGMA journal_mode=WAL"))
        && exec(QStringLiteral("PRAGMA synchronous=NORMAL"))
        && exec(QStringLiteral("CREATE TABLE IF NOT EXISTS files ("
                               " path TEXT PRIMARY KEY,"
                               " parent TEXT NOT NULL,"
                               " name TEXT NOT NULL,"
                               " name_lower TEXT NOT NULL,"
                               " ext TEXT NOT NULL,"
                               " size INTEGER NOT NULL,"
                               " mtime INTEGER NOT NULL,"
                               " is_dir INTEGER NOT NULL,"
                               " scan_id INTEGER NOT NULL DEFAULT 0)"))
        && exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_parent ON files(parent)"))
        && exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_ext ON files(ext)"))
        && exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_size ON files(size)"))
        && exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_mtime ON files(mtime)"))
        && exec(QStringLiteral("CREATE TABLE IF NOT EXISTS roots (path TEXT PRIMARY KEY, indexed_at INTEGER)"));
}

SearchIndex::~SearchIndex()
{
    {
        QSqlDatabase db = QSqlDatabase::database(m_connection, false);
        if (db.isOpen())
            db.close();
    }
    QSqlDatabase::removeDatabase(m_connection);
}

bool SearchIndex::exec(const QString &sql) const
{
    QSqlQuery q(QSqlDatabase::database(m_connection));
    if (!q.exec(sql)) {
        m_error = q.lastError().text();
        return false;
    }
    return true;
}

void SearchIndex::upsertEntry(QSqlQuery &insert, const QFileInfo &fi, qint64 scanId)
{
    const bool isDir = fi.isDir() && !fi.isSymLink();
    const QString path = fi.absoluteFilePath();
    insert.bindValue(0, path);
    insert.bindValue(1, fi.absolutePath());
    insert.bindValue(2, fi.fileName());
    insert.bindValue(3, fi.fileName().toLower());
    insert.bindValue(4, isDir ? QStringLiteral("") : fi.suffix().toLower()); // empty, not NULL
    insert.bindValue(5, isDir ? 0 : fi.size());
    insert.bindValue(6, fi.lastModified().toSecsSinceEpoch());
    insert.bindValue(7, isDir ? 1 : 0);
    insert.bindValue(8, scanId);
    insert.exec();
}

qint64 SearchIndex::indexTree(const QString &rootPath, const std::atomic_bool *cancel, const Progress &progress)
{
    if (!m_open)
        return -1;
    const QString root = normalized(rootPath);
    if (!QFileInfo(root).isDir()) {
        m_error = QStringLiteral("Not a folder: %1").arg(root);
        return -1;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connection);
    const qint64 scanId = QDateTime::currentMSecsSinceEpoch();

    QSqlQuery insert(db);
    insert.prepare(QStringLiteral(
        "INSERT INTO files(path, parent, name, name_lower, ext, size, mtime, is_dir, scan_id)"
        " VALUES(?,?,?,?,?,?,?,?,?)"
        " ON CONFLICT(path) DO UPDATE SET parent=excluded.parent, name=excluded.name,"
        " name_lower=excluded.name_lower, ext=excluded.ext, size=excluded.size,"
        " mtime=excluded.mtime, is_dir=excluded.is_dir, scan_id=excluded.scan_id"));

    qint64 count = 0;
    QElapsedTimer progressTimer;
    progressTimer.start();
    db.transaction();
    QDirIterator it(root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                    QDirIterator::Subdirectories); // does not follow symlinks
    while (it.hasNext()) {
        if (cancel && *cancel) {
            db.rollback();
            m_error = QStringLiteral("Cancelled");
            return -1;
        }
        it.next();
        upsertEntry(insert, it.fileInfo(), scanId);
        ++count;
        if (count % 5000 == 0) { // commit in batches: fast, and readers see progress
            db.commit();
            db.transaction();
        }
        if (progress && progressTimer.elapsed() > 150) {
            progress(count, it.fileInfo().absolutePath());
            progressTimer.restart();
        }
    }
    // Sweep entries under root that this crawl did not see.
    QSqlQuery sweep(db);
    sweep.prepare(QStringLiteral("DELETE FROM files WHERE scan_id <> ? AND (path = ? OR path LIKE ? ESCAPE '\\')"));
    sweep.bindValue(0, scanId);
    sweep.bindValue(1, root);
    sweep.bindValue(2, likeEscape(childPrefix(root)) + QLatin1Char('%'));
    sweep.exec();

    QSqlQuery rootQ(db);
    rootQ.prepare(QStringLiteral("INSERT OR REPLACE INTO roots(path, indexed_at) VALUES(?, ?)"));
    rootQ.bindValue(0, root);
    rootQ.bindValue(1, QDateTime::currentSecsSinceEpoch());
    rootQ.exec();
    db.commit();
    if (progress)
        progress(count, root);
    return count;
}

bool SearchIndex::removeSubtree(const QString &path)
{
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("DELETE FROM files WHERE path = ? OR path LIKE ? ESCAPE '\\'"));
    q.bindValue(0, path);
    q.bindValue(1, likeEscape(childPrefix(path)) + QLatin1Char('%'));
    return q.exec();
}

bool SearchIndex::refreshDirectory(const QString &dirPath)
{
    if (!m_open)
        return false;
    const QString dir = normalized(dirPath);
    QSqlDatabase db = QSqlDatabase::database(m_connection);
    db.transaction();

    // What the index thinks is in this folder.
    QSqlQuery existing(db);
    existing.prepare(QStringLiteral("SELECT path, size, mtime, is_dir FROM files WHERE parent = ?"));
    existing.bindValue(0, dir);
    existing.exec();
    struct Known { qint64 size; qint64 mtime; bool isDir; };
    QHash<QString, Known> known;
    while (existing.next())
        known.insert(existing.value(0).toString(),
                     {existing.value(1).toLongLong(), existing.value(2).toLongLong(), existing.value(3).toBool()});

    QSqlQuery insert(db);
    insert.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO files(path, parent, name, name_lower, ext, size, mtime, is_dir, scan_id)"
        " VALUES(?,?,?,?,?,?,?,?,?)"));

    if (QFileInfo(dir).isDir()) {
        const QFileInfoList entries = QDir(dir).entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo &fi : entries) {
            const QString path = fi.absoluteFilePath();
            const auto k = known.find(path);
            const bool isDir = fi.isDir() && !fi.isSymLink();
            if (k == known.end()) {
                upsertEntry(insert, fi, 0);
                if (isDir) {
                    // A new folder (e.g. moved in): index its contents too.
                    QDirIterator sub(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                                     QDirIterator::Subdirectories);
                    while (sub.hasNext()) {
                        sub.next();
                        upsertEntry(insert, sub.fileInfo(), 0);
                    }
                }
            } else {
                if (k->isDir != isDir || k->mtime != fi.lastModified().toSecsSinceEpoch()
                    || (!isDir && k->size != fi.size()))
                    upsertEntry(insert, fi, 0);
                known.erase(k);
            }
        }
    }
    for (auto it = known.cbegin(); it != known.cend(); ++it)
        removeSubtree(it.key()); // gone from disk
    return db.commit();
}

bool SearchIndex::removeRoot(const QString &rootPath)
{
    const QString root = normalized(rootPath);
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("DELETE FROM roots WHERE path = ?"));
    q.bindValue(0, root);
    return q.exec() && removeSubtree(root);
}

QStringList SearchIndex::roots() const
{
    QStringList result;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    if (q.exec(QStringLiteral("SELECT path FROM roots ORDER BY path")))
        while (q.next())
            result << q.value(0).toString();
    return result;
}

qint64 SearchIndex::entryCount() const
{
    QSqlQuery q(QSqlDatabase::database(m_connection));
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM files")) && q.next())
        return q.value(0).toLongLong();
    return 0;
}

QList<SearchResult> SearchIndex::search(const SearchQuery &query, int limit) const
{
    QList<SearchResult> results;
    if (!m_open || query.isEmpty())
        return results;

    QStringList where;
    QVariantList binds;
    for (const QString &term : query.terms) {
        where << QStringLiteral("name_lower LIKE ? ESCAPE '\\'");
        binds << QStringLiteral("%") + likeEscape(term) + QStringLiteral("%");
    }
    if (query.minSize >= 0) {
        where << QStringLiteral("size >= ?");
        binds << query.minSize;
    }
    if (query.maxSize >= 0) {
        where << QStringLiteral("size <= ?");
        binds << query.maxSize;
    }
    if (query.minSize >= 0 || query.maxSize >= 0 || !query.extensions.isEmpty() || query.filesOnly)
        where << QStringLiteral("is_dir = 0");
    if (query.foldersOnly)
        where << QStringLiteral("is_dir = 1");
    if (!query.extensions.isEmpty()) {
        QStringList marks;
        for (const QString &e : query.extensions) {
            marks << QStringLiteral("?");
            binds << e;
        }
        where << QStringLiteral("ext IN (%1)").arg(marks.join(QLatin1Char(',')));
    }
    if (query.modifiedAfter.isValid()) {
        where << QStringLiteral("mtime >= ?");
        binds << query.modifiedAfter.toSecsSinceEpoch();
    }
    if (query.modifiedBefore.isValid()) {
        where << QStringLiteral("mtime < ?");
        binds << query.modifiedBefore.toSecsSinceEpoch();
    }
    if (!query.under.isEmpty()) {
        where << QStringLiteral("path LIKE ? ESCAPE '\\'");
        binds << likeEscape(childPrefix(normalized(query.under))) + QLatin1Char('%');
    }

    // Exact and prefix name matches first, then the rest by name.
    QString order = QStringLiteral("name_lower");
    if (!query.terms.isEmpty()) {
        order = QStringLiteral("CASE WHEN name_lower = ? THEN 0 WHEN name_lower LIKE ? ESCAPE '\\' THEN 1 ELSE 2 END, "
                               "length(name_lower), name_lower");
    }
    const QString sql = QStringLiteral("SELECT path, name, size, mtime, is_dir FROM files WHERE %1 ORDER BY %2 LIMIT %3")
                            .arg(where.join(QStringLiteral(" AND ")), order)
                            .arg(qMax(1, limit));
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(sql);
    int i = 0;
    for (const QVariant &v : std::as_const(binds))
        q.bindValue(i++, v);
    if (!query.terms.isEmpty()) {
        const QString joined = query.terms.join(QLatin1Char(' '));
        q.bindValue(i++, joined);
        q.bindValue(i++, likeEscape(query.terms.first()) + QLatin1Char('%'));
    }
    if (!q.exec()) {
        m_error = q.lastError().text();
        return results;
    }
    while (q.next()) {
        SearchResult r;
        r.path = q.value(0).toString();
        r.name = q.value(1).toString();
        r.size = q.value(2).toLongLong();
        r.modified = QDateTime::fromSecsSinceEpoch(q.value(3).toLongLong());
        r.isDir = q.value(4).toBool();
        results << r;
    }
    return results;
}

} // namespace fm::search
