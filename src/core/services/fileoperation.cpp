#include "fileoperation.h"

#include <QFileInfo>
#include <QLocale>

namespace fm {

bool OperationInfo::isFinished() const
{
    switch (state) {
    case OperationState::Completed:
    case OperationState::CompletedWithErrors:
    case OperationState::Failed:
    case OperationState::Cancelled:
        return true;
    default:
        return false;
    }
}

int OperationInfo::percent() const
{
    if (bytesTotal > 0)
        return int(qBound<qint64>(qint64(0), bytesDone * 100 / bytesTotal, qint64(100)));
    if (itemsTotal > 0)
        return qBound(0, itemsDone * 100 / itemsTotal, 100);
    return isFinished() ? 100 : 0;
}

QString OperationInfo::description() const
{
    if (!label.isEmpty())
        return label;
    const QString what = sources.size() == 1
        ? QStringLiteral("\"%1\"").arg(QFileInfo(sources.first()).fileName())
        : QStringLiteral("%1 items").arg(sources.size());
    const QString where = QFileInfo(destination).fileName().isEmpty()
        ? destination
        : QFileInfo(destination).fileName();
    switch (type) {
    case OperationType::Copy: return QStringLiteral("Copying %1 to %2").arg(what, where);
    case OperationType::Move: return QStringLiteral("Moving %1 to %2").arg(what, where);
    case OperationType::Trash: return QStringLiteral("Moving %1 to Trash").arg(what);
    case OperationType::DeletePermanently: return QStringLiteral("Deleting %1").arg(what);
    case OperationType::Undo: return QStringLiteral("Undoing");
    }
    return {};
}

QString toString(OperationType type)
{
    switch (type) {
    case OperationType::Copy: return QStringLiteral("Copy");
    case OperationType::Move: return QStringLiteral("Move");
    case OperationType::Trash: return QStringLiteral("Trash");
    case OperationType::DeletePermanently: return QStringLiteral("Delete");
    case OperationType::Undo: return QStringLiteral("Undo");
    }
    return {};
}

QString toString(OperationState state)
{
    switch (state) {
    case OperationState::Queued: return QStringLiteral("Queued");
    case OperationState::Running: return QStringLiteral("Running");
    case OperationState::Paused: return QStringLiteral("Paused");
    case OperationState::Completed: return QStringLiteral("Done");
    case OperationState::CompletedWithErrors: return QStringLiteral("Done with errors");
    case OperationState::Failed: return QStringLiteral("Failed");
    case OperationState::Cancelled: return QStringLiteral("Cancelled");
    }
    return {};
}

QString formatBytes(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

QString formatDuration(qint64 seconds)
{
    if (seconds < 0)
        return QStringLiteral("—");
    if (seconds < 60)
        return QStringLiteral("%1 s").arg(seconds);
    if (seconds < 3600)
        return QStringLiteral("%1 min %2 s").arg(seconds / 60).arg(seconds % 60);
    return QStringLiteral("%1 h %2 min").arg(seconds / 3600).arg((seconds % 3600) / 60);
}

} // namespace fm
