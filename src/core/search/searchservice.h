#pragma once

#include "searchindex.h"

#include <QObject>
#include <QSet>
#include <QThreadPool>

#include <atomic>

class QFileSystemWatcher;
class QTimer;

namespace fm::search {

// Runs the search index in the background: crawls folders, keeps them
// current with QFileSystemWatcher, and answers queries off the UI thread.
// Results and progress arrive as signals on the owning (GUI) thread.
class SearchService : public QObject
{
    Q_OBJECT
public:
    explicit SearchService(const QString &databasePath, QObject *parent = nullptr);
    ~SearchService() override;

    static QString defaultDatabasePath();

    QStringList roots() const { return m_roots; }
    bool isIndexing() const { return m_indexing; }

    void addRoot(const QString &path);        // index (or re-index) a folder tree
    void removeRoot(const QString &path);
    void reindexAll();
    void cancelIndexing();
    void refreshDirectory(const QString &dir); // after a known change (e.g. our own file operations)

    // Returns a ticket; searchFinished carries the same ticket back.
    quint64 search(const QString &text, int limit = 1000);

signals:
    void rootsChanged(const QStringList &roots);
    void indexingStarted(const QString &root);
    void indexingProgress(qint64 count, const QString &currentDir);
    void indexingFinished(const QString &root, qint64 count, qint64 elapsedMs, bool ok);
    void searchFinished(quint64 ticket, const QList<fm::search::SearchResult> &results,
                        qint64 elapsedMs, const QStringList &queryErrors);

private:
    void startNextIndexJob();
    void watchTree(const QString &root);
    void flushPendingRefresh();

    QString m_dbPath;
    QThreadPool m_indexPool;  // one crawler at a time
    QThreadPool m_searchPool; // queries never wait behind a crawl
    QStringList m_roots;
    QStringList m_indexQueue;
    bool m_indexing = false;
    std::atomic_bool m_cancel{false};
    std::atomic<quint64> m_latestTicket{0};
    QFileSystemWatcher *m_watcher;
    QSet<QString> m_pendingRefresh;
    QTimer *m_refreshTimer;
};

} // namespace fm::search

Q_DECLARE_METATYPE(QList<fm::search::SearchResult>)
