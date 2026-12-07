#include "trash.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace fm::platform {

TrashResult moveToTrash(const QString &path)
{
    TrashResult result;
    if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink()) {
        result.error = QStringLiteral("File does not exist");
        return result;
    }
    QString trashed;
    if (!QFile::moveToTrash(path, &trashed)) {
        result.error = QStringLiteral("Could not move to Trash");
        return result;
    }
    result.ok = true;
    result.pathInTrash = trashed;
    return result;
}

static void removeTrashMetadata(const QString &pathInTrash)
{
#if defined(Q_OS_WIN)
    // Recycle Bin stores $Rxxxx (data) next to $Ixxxx (metadata).
    const QFileInfo fi(pathInTrash);
    QString name = fi.fileName();
    if (name.startsWith(QLatin1String("$R"))) {
        name[1] = QLatin1Char('I');
        QFile::remove(fi.dir().filePath(name));
    }
#elif defined(Q_OS_UNIX) && !defined(Q_OS_DARWIN)
    // freedesktop.org Trash: <trash>/files/<name> + <trash>/info/<name>.trashinfo
    const QFileInfo fi(pathInTrash);
    QDir trashRoot = fi.dir();
    if (trashRoot.dirName() == QLatin1String("files") && trashRoot.cdUp())
        QFile::remove(trashRoot.filePath(QStringLiteral("info/") + fi.fileName() + QStringLiteral(".trashinfo")));
#else
    Q_UNUSED(pathInTrash);
#endif
}

bool restoreFromTrash(const QString &pathInTrash, const QString &originalPath, QString *error)
{
    const QFileInfo src(pathInTrash);
    if (!src.exists() && !src.isSymLink()) {
        if (error)
            *error = QStringLiteral("Item is no longer in the Trash");
        return false;
    }
    if (QFileInfo::exists(originalPath)) {
        if (error)
            *error = QStringLiteral("Something already exists at the original location");
        return false;
    }
    QDir().mkpath(QFileInfo(originalPath).absolutePath());
    if (!QDir().rename(pathInTrash, originalPath)) {
        if (error)
            *error = QStringLiteral("Could not restore from Trash");
        return false;
    }
    removeTrashMetadata(pathInTrash);
    return true;
}

} // namespace fm::platform
