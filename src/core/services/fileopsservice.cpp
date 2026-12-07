#include "fileopsservice.h"

#include "platform/trash.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QWaitCondition>
#include <QtConcurrent/QtConcurrentRun>

#include <atomic>
#include <functional>

namespace fm {

struct FileOpsService::Job
{
    OperationInfo info;          // guarded by mutex
    ConflictPolicy policy = ConflictPolicy::AutoRename;
    QList<UndoStep> undoInput;   // Undo jobs: steps to reverse
    QList<UndoStep> undoOutput;  // steps recorded while running (worker only)
    mutable QMutex mutex;
    QWaitCondition resumeCond;
    std::atomic_bool pauseRequested{false};
    std::atomic_bool cancelRequested{false};

    OperationInfo snapshot() const
    {
        QMutexLocker lock(&mutex);
        return info;
    }
};

namespace {

constexpr qint64 kChunkSize = 1 << 20; // 1 MiB
constexpr qint64 kNotifyIntervalMs = 100;

const QDir::Filters kAllEntries = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System;

bool exists(const QFileInfo &fi) { return fi.exists() || fi.isSymLink(); }
bool exists(const QString &path) { return exists(QFileInfo(path)); }

// Total bytes below path, without following symlinks.
qint64 treeSize(const QString &path, const std::atomic_bool &cancel)
{
    const QFileInfo fi(path);
    if (fi.isSymLink() || !fi.isDir())
        return fi.isSymLink() ? 0 : fi.size();
    qint64 total = 0;
    QDirIterator it(path, kAllEntries);
    while (it.hasNext() && !cancel) {
        it.next();
        const QFileInfo child = it.fileInfo();
        total += (child.isDir() && !child.isSymLink()) ? treeSize(child.filePath(), cancel)
                                                       : (child.isSymLink() ? 0 : child.size());
    }
    return total;
}

bool isSameOrInside(const QString &path, const QString &parent)
{
    const QString p = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    const QString d = QDir::cleanPath(QFileInfo(parent).absoluteFilePath());
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    return p.compare(d, cs) == 0 || p.startsWith(d.endsWith(QLatin1Char('/')) ? d : d + QLatin1Char('/'), cs);
}

// Runs one Job on a worker thread.
class Worker
{
public:
    Worker(FileOpsService::Job &job, std::function<void(const OperationInfo &)> notify)
        : m_job(job), m_notify(std::move(notify)) {}

    void run()
    {
        m_activeTimer.start();
        setState(OperationState::Running);
        notify(true);

        scan();
        if (!checkpoint()) {
            finish();
            return;
        }

        const OperationInfo start = m_job.snapshot();
        switch (start.type) {
        case OperationType::Copy:
        case OperationType::Move:
            if (!QFileInfo(start.destination).isDir()) {
                addError(start.destination, QStringLiteral("Destination folder does not exist"));
                break;
            }
            for (const QString &src : start.sources) {
                if (!checkpoint())
                    break;
                transferTopLevel(src, start.destination, start.type == OperationType::Move);
                itemDone();
            }
            break;
        case OperationType::Trash:
            for (const QString &src : start.sources) {
                if (!checkpoint())
                    break;
                setCurrent(src);
                const auto r = platform::moveToTrash(src);
                if (r.ok)
                    record({UndoStep::RestoreFromTrash, r.pathInTrash, src});
                else
                    addError(src, r.error);
                itemDone();
            }
            break;
        case OperationType::DeletePermanently:
            for (const QString &src : start.sources) {
                if (!checkpoint())
                    break;
                setCurrent(src);
                if (!removeTree(src))
                    addError(src, QStringLiteral("Could not delete"));
                itemDone();
            }
            break;
        case OperationType::Undo:
            for (int i = m_job.undoInput.size() - 1; i >= 0; --i) {
                if (!checkpoint())
                    break;
                undoStep(m_job.undoInput.at(i));
                itemDone();
            }
            break;
        }
        finish();
    }

private:
    // ---- pause / cancel -------------------------------------------------
    bool checkpoint()
    {
        if (m_job.cancelRequested)
            return false;
        if (m_job.pauseRequested) {
            const qint64 pausedAt = m_activeTimer.elapsed();
            setState(OperationState::Paused);
            notify(true);
            {
                QMutexLocker lock(&m_job.mutex);
                while (m_job.pauseRequested && !m_job.cancelRequested)
                    m_job.resumeCond.wait(&m_job.mutex);
            }
            m_pausedMs += m_activeTimer.elapsed() - pausedAt;
            if (m_job.cancelRequested)
                return false;
            setState(OperationState::Running);
            notify(true);
        }
        return true;
    }

    // ---- progress -------------------------------------------------------
    void setState(OperationState s)
    {
        QMutexLocker lock(&m_job.mutex);
        m_job.info.state = s;
    }

    void setCurrent(const QString &path)
    {
        {
            QMutexLocker lock(&m_job.mutex);
            m_job.info.currentItem = path;
        }
        notify(false);
    }

    void addBytes(qint64 n)
    {
        {
            QMutexLocker lock(&m_job.mutex);
            m_job.info.bytesDone += n;
            const qint64 activeMs = qMax<qint64>(1, m_activeTimer.elapsed() - m_pausedMs);
            m_job.info.bytesPerSecond = double(m_job.info.bytesDone) * 1000.0 / double(activeMs);
            const qint64 remaining = m_job.info.bytesTotal - m_job.info.bytesDone;
            m_job.info.secondsRemaining = m_job.info.bytesPerSecond > 0
                ? qint64(double(remaining) / m_job.info.bytesPerSecond)
                : -1;
        }
        notify(false);
    }

    void itemDone()
    {
        {
            QMutexLocker lock(&m_job.mutex);
            ++m_job.info.itemsDone;
        }
        notify(false);
    }

    void addError(const QString &path, const QString &message)
    {
        QMutexLocker lock(&m_job.mutex);
        m_job.info.errors.append({path, message});
    }

    void record(const UndoStep &step) { m_job.undoOutput.append(step); }

    void notify(bool force)
    {
        if (!force && m_notifyTimer.isValid() && m_notifyTimer.elapsed() < kNotifyIntervalMs)
            return;
        m_notifyTimer.restart();
        m_notify(m_job.snapshot());
    }

    void scan()
    {
        const OperationInfo start = m_job.snapshot();
        qint64 total = 0;
        int items = start.sources.size();
        if (start.type == OperationType::Copy || start.type == OperationType::Move) {
            for (const QString &src : start.sources)
                total += treeSize(src, m_job.cancelRequested);
        } else if (start.type == OperationType::Undo) {
            items = m_job.undoInput.size();
        }
        QMutexLocker lock(&m_job.mutex);
        m_job.info.bytesTotal = total;
        m_job.info.itemsTotal = items;
    }

    void finish()
    {
        {
            QMutexLocker lock(&m_job.mutex);
            OperationInfo &i = m_job.info;
            i.currentItem.clear();
            i.secondsRemaining = 0;
            if (m_job.cancelRequested)
                i.state = OperationState::Cancelled;
            else if (i.errors.isEmpty())
                i.state = OperationState::Completed;
            else if (i.errors.size() >= i.itemsTotal && m_job.undoOutput.isEmpty())
                i.state = OperationState::Failed;
            else
                i.state = OperationState::CompletedWithErrors;
        }
        notify(true);
    }

    // ---- copy / move ----------------------------------------------------
    void transferTopLevel(const QString &src, const QString &destDir, bool isMove)
    {
        setCurrent(src);
        const QFileInfo srcInfo(src);
        if (!exists(srcInfo)) {
            addError(src, QStringLiteral("Source does not exist"));
            return;
        }
        if (srcInfo.isDir() && !srcInfo.isSymLink() && isSameOrInside(destDir, src)) {
            addError(src, isMove ? QStringLiteral("Cannot move a folder into itself")
                                 : QStringLiteral("Cannot copy a folder into itself"));
            return;
        }

        QString target = QDir(destDir).filePath(srcInfo.fileName());
        const bool sameItem = isSameOrInside(target, src) && isSameOrInside(src, target);
        if (sameItem && isMove)
            return; // moving onto itself: nothing to do

        if (exists(target)) {
            ConflictPolicy policy = m_job.policy;
            if (sameItem)
                policy = ConflictPolicy::AutoRename; // never overwrite the source with itself
            switch (policy) {
            case ConflictPolicy::Skip:
                addBytes(treeSize(src, m_job.cancelRequested));
                return;
            case ConflictPolicy::AutoRename:
                target = FileOpsService::uniqueName(destDir, srcInfo.fileName());
                break;
            case ConflictPolicy::Overwrite: {
                const QFileInfo t(target);
                // Folder onto folder merges; anything else replaces.
                if (!(t.isDir() && !t.isSymLink() && srcInfo.isDir() && !srcInfo.isSymLink())) {
                    if (!removeTree(target)) {
                        addError(target, QStringLiteral("Could not replace existing item"));
                        return;
                    }
                }
                break;
            }
            }
        }

        if (isMove) {
            if (!exists(target) && QDir().rename(src, target)) {
                addBytes(treeSize(target, m_job.cancelRequested));
                record({UndoStep::MoveBack, target, src});
                return;
            }
            // Different volume (or merge): copy, then delete the source.
            const bool targetExisted = exists(target);
            const int errorsBefore = errorCount();
            if (copyTree(src, target) && errorCount() == errorsBefore) {
                if (!removeTree(src))
                    addError(src, QStringLiteral("Copied, but could not remove the original"));
                if (!targetExisted)
                    record({UndoStep::MoveBack, target, src});
            } else if (!targetExisted) {
                removeTree(target); // roll back the partial copy
            }
            return;
        }

        const bool targetExisted = exists(target);
        const bool ok = copyTree(src, target);
        if (!targetExisted && exists(target)) {
            if (ok)
                record({UndoStep::RemoveCreated, target, {}});
            else
                removeTree(target); // partial copy after cancel
        }
    }

    int errorCount() const
    {
        QMutexLocker lock(&m_job.mutex);
        return m_job.info.errors.size();
    }

    // Returns false if cancelled. Per-item failures are recorded as errors
    // and copying continues with the next item.
    bool copyTree(const QString &src, const QString &dst)
    {
        const QFileInfo fi(src);
        if (fi.isSymLink()) {
            if (exists(dst))
                QFile::remove(dst);
            if (!QFile::link(fi.symLinkTarget(), dst))
                addError(src, QStringLiteral("Could not copy link"));
            return true;
        }
        if (!fi.isDir())
            return copyFile(src, dst);

        if (!QFileInfo(dst).isDir() && !QDir().mkpath(dst)) {
            addError(dst, QStringLiteral("Could not create folder"));
            addBytes(treeSize(src, m_job.cancelRequested));
            return true;
        }
        QDirIterator it(src, kAllEntries);
        while (it.hasNext()) {
            it.next();
            if (!checkpoint())
                return false;
            const QString childDst = QDir(dst).filePath(it.fileName());
            if (exists(childDst) && !QFileInfo(childDst).isDir())
                removeTree(childDst); // only reachable in Overwrite/merge mode
            if (!copyTree(it.filePath(), childDst))
                return false;
        }
        QFile::setPermissions(dst, fi.permissions());
        return true;
    }

    bool copyFile(const QString &src, const QString &dst)
    {
        setCurrent(src);
        QFile in(src);
        if (!in.open(QIODevice::ReadOnly)) {
            addError(src, in.errorString());
            addBytes(QFileInfo(src).size());
            return true;
        }
        if (exists(dst))
            QFile::remove(dst);
        QFile out(dst);
        if (!out.open(QIODevice::WriteOnly)) {
            addError(dst, out.errorString());
            addBytes(in.size());
            return true;
        }
        QByteArray buffer;
        buffer.resize(int(kChunkSize));
        qint64 copied = 0;
        while (!in.atEnd()) {
            if (!checkpoint()) {
                out.close();
                QFile::remove(dst);
                return false;
            }
            const qint64 n = in.read(buffer.data(), kChunkSize);
            if (n < 0 || out.write(buffer.constData(), n) != n) {
                addError(src, n < 0 ? in.errorString() : out.errorString());
                out.close();
                QFile::remove(dst);
                addBytes(in.size() - copied);
                return true;
            }
            copied += n;
            addBytes(n);
        }
        out.flush();
        out.setFileTime(in.fileTime(QFileDevice::FileModificationTime), QFileDevice::FileModificationTime);
        out.close();
        QFile::setPermissions(dst, in.permissions());
        return true;
    }

    bool removeTree(const QString &path)
    {
        const QFileInfo fi(path);
        if (fi.isDir() && !fi.isSymLink())
            return QDir(path).removeRecursively();
        return QFile::remove(path);
    }

    // ---- undo -----------------------------------------------------------
    void undoStep(const UndoStep &step)
    {
        setCurrent(step.from);
        switch (step.kind) {
        case UndoStep::RemoveCreated: {
            if (!exists(step.from))
                return; // already gone
            const auto r = platform::moveToTrash(step.from);
            if (!r.ok)
                addError(step.from, r.error);
            break;
        }
        case UndoStep::MoveBack: {
            if (!exists(step.from)) {
                addError(step.from, QStringLiteral("Item no longer exists"));
                return;
            }
            if (exists(step.to)) {
                addError(step.to, QStringLiteral("Original location is occupied"));
                return;
            }
            QDir().mkpath(QFileInfo(step.to).absolutePath());
            if (QDir().rename(step.from, step.to))
                return;
            const int before = errorCount();
            if (copyTree(step.from, step.to) && errorCount() == before)
                removeTree(step.from);
            break;
        }
        case UndoStep::RestoreFromTrash: {
            QString error;
            if (!platform::restoreFromTrash(step.from, step.to, &error))
                addError(step.to, error);
            break;
        }
        }
    }

    FileOpsService::Job &m_job;
    std::function<void(const OperationInfo &)> m_notify;
    QElapsedTimer m_activeTimer;
    QElapsedTimer m_notifyTimer;
    qint64 m_pausedMs = 0;
};

} // namespace

// ============================================================================

FileOpsService::FileOpsService(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<fm::OperationInfo>();
    qRegisterMetaType<fm::OperationId>("fm::OperationId");
    m_pool.setMaxThreadCount(1);
    connect(&m_watcher, &QFutureWatcher<void>::finished, this, &FileOpsService::onJobFinished);
}

FileOpsService::~FileOpsService()
{
    cancelAll();
    m_pool.waitForDone();
}

OperationId FileOpsService::copy(const QStringList &sources, const QString &destDir, ConflictPolicy policy)
{
    return enqueue(OperationType::Copy, sources, destDir, policy);
}

OperationId FileOpsService::move(const QStringList &sources, const QString &destDir, ConflictPolicy policy)
{
    return enqueue(OperationType::Move, sources, destDir, policy);
}

OperationId FileOpsService::moveToTrash(const QStringList &paths)
{
    return enqueue(OperationType::Trash, paths, {}, ConflictPolicy::Skip);
}

OperationId FileOpsService::deletePermanently(const QStringList &paths)
{
    return enqueue(OperationType::DeletePermanently, paths, {}, ConflictPolicy::Skip);
}

OperationId FileOpsService::enqueue(OperationType type, const QStringList &sources, const QString &dest,
                                    ConflictPolicy policy, const QString &label,
                                    const QList<UndoStep> &undoSteps)
{
    if (sources.isEmpty() && type != OperationType::Undo)
        return 0;
    auto job = std::make_shared<Job>();
    job->info.id = m_nextId++;
    job->info.type = type;
    job->info.sources = sources;
    job->info.destination = dest;
    job->info.itemsTotal = type == OperationType::Undo ? undoSteps.size() : sources.size();
    job->info.label = label;
    job->policy = policy;
    job->undoInput = undoSteps;

    m_jobs.insert(job->info.id, job);
    m_order.append(job->info.id);
    m_queue.append(job);
    emit operationAdded(job->info);
    startNext();
    return job->info.id;
}

void FileOpsService::startNext()
{
    if (m_running)
        return;
    // Paused jobs that have not started yet keep their place but are skipped.
    int next = -1;
    for (int i = 0; i < m_queue.size(); ++i) {
        if (!m_queue.at(i)->pauseRequested) {
            next = i;
            break;
        }
    }
    if (next < 0) {
        if (m_queue.isEmpty())
            emit idle();
        return;
    }
    m_running = m_queue.takeAt(next);
    std::shared_ptr<Job> job = m_running;
    auto notify = [this](const OperationInfo &info) { emit operationUpdated(info); };
    m_watcher.setFuture(QtConcurrent::run(&m_pool, [job, notify] {
        Worker(*job, notify).run();
    }));
}

void FileOpsService::onJobFinished()
{
    std::shared_ptr<Job> job = std::move(m_running);
    m_running.reset();
    if (!job)
        return;
    const OperationInfo info = job->snapshot();
    if (info.type != OperationType::Undo && !job->undoOutput.isEmpty()) {
        QString label;
        switch (info.type) {
        case OperationType::Copy: label = QStringLiteral("Copy"); break;
        case OperationType::Move: label = QStringLiteral("Move"); break;
        case OperationType::Trash: label = QStringLiteral("Move to Trash"); break;
        default: break;
        }
        const int n = job->undoOutput.size();
        label += n == 1 ? QStringLiteral(" \"%1\"").arg(QFileInfo(info.sources.value(0)).fileName())
                        : QStringLiteral(" %1 items").arg(n);
        pushUndo({label, job->undoOutput});
    }
    emit operationFinished(info);
    startNext();
}

void FileOpsService::pushUndo(const UndoRecord &record)
{
    m_undoStack.append(record);
    while (m_undoStack.size() > kMaxUndo)
        m_undoStack.removeFirst();
    emit undoAvailableChanged(true);
}

QString FileOpsService::undoLabel() const
{
    return m_undoStack.isEmpty() ? QString() : m_undoStack.last().label;
}

OperationId FileOpsService::undo()
{
    if (m_undoStack.isEmpty())
        return 0;
    const UndoRecord record = m_undoStack.takeLast();
    emit undoAvailableChanged(!m_undoStack.isEmpty());
    return enqueue(OperationType::Undo, {}, {}, ConflictPolicy::Skip,
                   QStringLiteral("Undo %1").arg(record.label), record.steps);
}

bool FileOpsService::rename(const QString &path, const QString &newName, QString *error)
{
    auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };
    if (newName.isEmpty() || newName.contains(QLatin1Char('/')) || newName.contains(QLatin1Char('\\')))
        return fail(QStringLiteral("Invalid name"));
    const QFileInfo fi(path);
    if (!exists(fi))
        return fail(QStringLiteral("File does not exist"));
    if (fi.fileName() == newName)
        return true;
    const QString target = fi.dir().filePath(newName);
    // Case-only rename on case-insensitive file systems: target "exists" but is the same file.
    if (exists(target) && fi.fileName().compare(newName, Qt::CaseInsensitive) != 0)
        return fail(QStringLiteral("An item named \"%1\" already exists").arg(newName));
    if (!QDir().rename(path, target))
        return fail(QStringLiteral("Could not rename"));
    pushUndo({QStringLiteral("Rename \"%1\"").arg(fi.fileName()), {{UndoStep::MoveBack, target, path}}});
    return true;
}

bool FileOpsService::renameBatch(const QList<QPair<QString, QString>> &renames, QString *error)
{
    auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };
    struct Item
    {
        QString original;
        QString temp;
        QString final;
    };
    QList<Item> items;
    for (const auto &[path, newName] : renames) {
        const QFileInfo fi(path);
        if (newName.isEmpty() || newName.contains(QLatin1Char('/')) || newName.contains(QLatin1Char('\\')))
            return fail(QStringLiteral("Invalid name \"%1\"").arg(newName));
        if (!exists(fi))
            return fail(QStringLiteral("\"%1\" no longer exists").arg(fi.fileName()));
        if (fi.fileName() == newName)
            continue;
        items.append({fi.absoluteFilePath(), QString(), fi.dir().filePath(newName)});
    }
    if (items.isEmpty())
        return true;

    // Phase 1: move everything out of the way under unique temporary names.
    QList<UndoStep> steps;
    auto rollback = [&] {
        for (int i = int(steps.size()) - 1; i >= 0; --i)
            QDir().rename(steps.at(i).from, steps.at(i).to);
    };
    int n = 0;
    for (Item &item : items) {
        const QFileInfo fi(item.original);
        do {
            item.temp = fi.dir().filePath(QStringLiteral(".fm-rename-%1-%2.tmp").arg(QCoreApplication::applicationPid()).arg(n++));
        } while (exists(item.temp));
        if (!QDir().rename(item.original, item.temp)) {
            rollback();
            return fail(QStringLiteral("Could not rename \"%1\"").arg(fi.fileName()));
        }
        steps.append({UndoStep::MoveBack, item.temp, item.original});
    }
    // Phase 2: temporary names to final names.
    for (const Item &item : std::as_const(items)) {
        if (exists(item.final) || !QDir().rename(item.temp, item.final)) {
            rollback();
            return fail(QStringLiteral("Could not rename to \"%1\"").arg(QFileInfo(item.final).fileName()));
        }
        steps.append({UndoStep::MoveBack, item.final, item.temp});
    }
    // Undo runs these in reverse: final -> temp for all, then temp -> original.
    pushUndo({items.size() == 1 ? QStringLiteral("Rename \"%1\"").arg(QFileInfo(items.first().original).fileName())
                                : QStringLiteral("Rename %1 items").arg(items.size()),
              steps});
    return true;
}

bool FileOpsService::createFolder(const QString &parentDir, const QString &name,
                                  QString *createdPath, QString *error)
{
    const QString path = uniqueName(parentDir, name);
    if (!QDir().mkdir(path)) {
        if (error)
            *error = QStringLiteral("Could not create folder");
        return false;
    }
    if (createdPath)
        *createdPath = path;
    pushUndo({QStringLiteral("New Folder \"%1\"").arg(QFileInfo(path).fileName()),
              {{UndoStep::RemoveCreated, path, {}}}});
    return true;
}

bool FileOpsService::createFile(const QString &parentDir, const QString &name,
                                QString *createdPath, QString *error)
{
    const QString path = uniqueName(parentDir, name);
    QFile f(path);
    if (!f.open(QIODevice::NewOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.close();
    if (createdPath)
        *createdPath = path;
    pushUndo({QStringLiteral("New File \"%1\"").arg(QFileInfo(path).fileName()),
              {{UndoStep::RemoveCreated, path, {}}}});
    return true;
}

void FileOpsService::pause(OperationId id)
{
    auto job = m_jobs.value(id);
    if (!job || job->snapshot().isFinished())
        return;
    job->pauseRequested = true;
    {
        QMutexLocker lock(&job->mutex);
        if (job->info.state == OperationState::Queued)
            job->info.state = OperationState::Paused;
    }
    emit operationUpdated(job->snapshot());
}

void FileOpsService::resume(OperationId id)
{
    auto job = m_jobs.value(id);
    if (!job)
        return;
    {
        QMutexLocker lock(&job->mutex);
        job->pauseRequested = false;
        if (job != m_running && job->info.state == OperationState::Paused)
            job->info.state = OperationState::Queued;
        job->resumeCond.wakeAll();
    }
    emit operationUpdated(job->snapshot());
    startNext();
}

void FileOpsService::cancel(OperationId id)
{
    auto job = m_jobs.value(id);
    if (!job)
        return;
    {
        QMutexLocker lock(&job->mutex);
        job->cancelRequested = true;
        job->resumeCond.wakeAll();
    }
    if (m_queue.removeOne(job)) {
        {
            QMutexLocker lock(&job->mutex);
            job->info.state = OperationState::Cancelled;
        }
        const OperationInfo info = job->snapshot();
        emit operationUpdated(info);
        emit operationFinished(info);
        if (!m_running && m_queue.isEmpty())
            emit idle();
    }
}

void FileOpsService::cancelAll()
{
    const auto ids = m_jobs.keys();
    for (OperationId id : ids)
        cancel(id);
}

OperationInfo FileOpsService::info(OperationId id) const
{
    auto job = m_jobs.value(id);
    return job ? job->snapshot() : OperationInfo{};
}

QList<OperationInfo> FileOpsService::operations() const
{
    QList<OperationInfo> result;
    for (OperationId id : m_order)
        result.append(m_jobs.value(id)->snapshot());
    return result;
}

bool FileOpsService::isIdle() const
{
    return !m_running && m_queue.isEmpty();
}

void FileOpsService::clearFinished()
{
    for (auto it = m_order.begin(); it != m_order.end();) {
        auto job = m_jobs.value(*it);
        if (job != m_running && job->snapshot().isFinished()) {
            const OperationId id = *it;
            m_jobs.remove(id);
            it = m_order.erase(it);
            emit operationRemoved(id);
        } else {
            ++it;
        }
    }
}

QString FileOpsService::uniqueName(const QString &dir, const QString &fileName)
{
    const QDir d(dir);
    QString candidate = d.filePath(fileName);
    if (!exists(candidate))
        return candidate;

    // Keep multi-part extensions like .tar.gz together; dotfiles have no extension.
    QString base = fileName;
    QString ext;
    const int dot = fileName.indexOf(QLatin1Char('.'), 1);
    if (dot > 0 && !QFileInfo(d.filePath(fileName)).isDir()) {
        base = fileName.left(dot);
        ext = fileName.mid(dot);
    }
    for (int i = 1;; ++i) {
        candidate = d.filePath(QStringLiteral("%1 (%2)%3").arg(base).arg(i).arg(ext));
        if (!exists(candidate))
            return candidate;
    }
}

} // namespace fm
