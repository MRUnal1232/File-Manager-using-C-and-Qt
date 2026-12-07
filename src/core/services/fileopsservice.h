#pragma once

#include "fileoperation.h"

#include <QFutureWatcher>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QThreadPool>

#include <memory>

namespace fm {

// Service layer: a queue of long-running file operations executed one at a
// time on a worker thread. Each operation can be paused, resumed and
// cancelled, reports progress/speed/ETA through signals, and records undo
// steps. Quick operations (rename, new folder/file) run synchronously but are
// recorded in the same undo history.
//
// All public methods must be called from the thread that owns the service
// (normally the GUI thread). Signals may be emitted from the worker thread;
// connect with the default AutoConnection and they arrive queued.
class FileOpsService : public QObject
{
    Q_OBJECT
public:
    explicit FileOpsService(QObject *parent = nullptr);
    ~FileOpsService() override;

    OperationId copy(const QStringList &sources, const QString &destDir,
                     ConflictPolicy policy = ConflictPolicy::AutoRename);
    OperationId move(const QStringList &sources, const QString &destDir,
                     ConflictPolicy policy = ConflictPolicy::AutoRename);
    OperationId moveToTrash(const QStringList &paths);
    OperationId deletePermanently(const QStringList &paths); // not undoable

    bool rename(const QString &path, const QString &newName, QString *error = nullptr);
    // Renames several items at once (each pair: current path, new file name).
    // Uses temporary names first, so swaps like a<->b work. All-or-nothing:
    // on failure, everything already renamed is put back. One undo step.
    bool renameBatch(const QList<QPair<QString, QString>> &renames, QString *error = nullptr);
    bool createFolder(const QString &parentDir, const QString &name,
                      QString *createdPath = nullptr, QString *error = nullptr);
    bool createFile(const QString &parentDir, const QString &name,
                    QString *createdPath = nullptr, QString *error = nullptr);

    void pause(OperationId id);
    void resume(OperationId id);
    void cancel(OperationId id);
    void cancelAll();

    bool canUndo() const { return !m_undoStack.isEmpty(); }
    QString undoLabel() const;
    // Queues an operation that reverses the most recent undoable action.
    // Returns its id, or 0 if there is nothing to undo.
    OperationId undo();

    OperationInfo info(OperationId id) const;
    QList<OperationInfo> operations() const;
    bool isIdle() const;
    void clearFinished();

    // Returns "name (1).ext", "name (2).ext", ... — first free name in dir.
    static QString uniqueName(const QString &dir, const QString &fileName);

    struct Job;

signals:
    void operationAdded(const fm::OperationInfo &info);
    void operationUpdated(const fm::OperationInfo &info);
    void operationFinished(const fm::OperationInfo &info);
    void operationRemoved(fm::OperationId id);
    void undoAvailableChanged(bool available);
    void idle();

private:
    OperationId enqueue(OperationType type, const QStringList &sources, const QString &dest,
                        ConflictPolicy policy, const QString &label = {},
                        const QList<UndoStep> &undoSteps = {});
    void startNext();
    void onJobFinished();
    void pushUndo(const UndoRecord &record);

    QThreadPool m_pool;
    QHash<OperationId, std::shared_ptr<Job>> m_jobs;
    QList<OperationId> m_order; // insertion order, for operations()
    QList<std::shared_ptr<Job>> m_queue;
    std::shared_ptr<Job> m_running;
    QFutureWatcher<void> m_watcher;
    QList<UndoRecord> m_undoStack;
    OperationId m_nextId = 1;
    static constexpr int kMaxUndo = 50;
};

} // namespace fm
