#pragma once

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

namespace fm {

using OperationId = quint64;

enum class OperationType { Copy, Move, Trash, DeletePermanently, Undo };

enum class OperationState {
    Queued,
    Running,
    Paused,
    Completed,
    CompletedWithErrors,
    Failed,
    Cancelled
};

// What to do when the destination already has an item with the same name.
enum class ConflictPolicy { AutoRename, Overwrite, Skip };

struct OperationError
{
    QString path;
    QString message;
};

// Snapshot of an operation. Safe to copy across threads.
struct OperationInfo
{
    OperationId id = 0;
    OperationType type = OperationType::Copy;
    OperationState state = OperationState::Queued;
    QStringList sources;
    QString destination;

    qint64 bytesDone = 0;
    qint64 bytesTotal = 0;
    int itemsDone = 0;
    int itemsTotal = 0;
    double bytesPerSecond = 0.0;
    qint64 secondsRemaining = -1; // -1 = unknown
    QString currentItem;
    QList<OperationError> errors;
    QString label; // optional, e.g. "Undo Move"

    bool isFinished() const;
    int percent() const;
    QString description() const;
};

// One reversible step recorded by a finished operation.
struct UndoStep
{
    enum Kind {
        RemoveCreated,    // `from` was created by us: move it to Trash
        MoveBack,         // move `from` back to `to`
        RestoreFromTrash  // `from` is the path in Trash, `to` the original path
    };
    Kind kind = RemoveCreated;
    QString from;
    QString to;
};

struct UndoRecord
{
    QString label; // "Copy 3 items", "Rename report.txt"
    QList<UndoStep> steps;
};

QString toString(OperationType type);
QString toString(OperationState state);
QString formatBytes(qint64 bytes);
QString formatDuration(qint64 seconds);

} // namespace fm

Q_DECLARE_METATYPE(fm::OperationInfo)
