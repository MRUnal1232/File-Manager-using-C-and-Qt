#pragma once

#include "searchquery.h"

#include <QList>
#include <QString>

class QFileInfo;
class QSqlQuery;

#include <atomic>
#include <functional>

namespace fm::search {

struct SearchResult
{
    QString path;
    QString name;
    qint64 size = 0;
    QDateTime modified;
    bool isDir = false;
};

// SQLite-backed index of file names and attributes. Each instance owns its
// own database connection, so create one per thread (the database file is
// shared; SQLite WAL mode lets readers run while the crawler writes).
class SearchIndex
{
public:
    explicit SearchIndex(const QString &databasePath);
    ~SearchIndex();
    SearchIndex(const SearchIndex &) = delete;
    SearchIndex &operator=(const SearchIndex &) = delete;

    bool isOpen() const { return m_open; }
    QString lastError() const { return m_error; }

    using Progress = std::function<void(qint64 indexed, const QString &currentDir)>;

    // Crawls root recursively and makes the index match it. Returns the
    // number of entries indexed, or -1 on error/cancel.
    qint64 indexTree(const QString &root, const std::atomic_bool *cancel = nullptr,
                     const Progress &progress = {});

    // Re-reads one folder (not recursive): adds new entries, updates changed
    // ones and removes entries (and their subtrees) that are gone.
    bool refreshDirectory(const QString &dir);

    bool removeRoot(const QString &root);
    QStringList roots() const;
    qint64 entryCount() const;

    QList<SearchResult> search(const SearchQuery &query, int limit = 1000) const;

private:
    bool exec(const QString &sql) const;
    void upsertEntry(QSqlQuery &insert, const QFileInfo &fi, qint64 scanId);
    bool removeSubtree(const QString &path);

    QString m_connection;
    bool m_open = false;
    mutable QString m_error;
};

} // namespace fm::search
