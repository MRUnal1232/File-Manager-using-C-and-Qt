#pragma once

#include <QString>

// Platform layer: hides OS differences in how the Trash / Recycle Bin works.
namespace fm::platform {

struct TrashResult
{
    bool ok = false;
    QString pathInTrash; // where the item now lives, needed to restore it
    QString error;
};

// Moves a file or folder to the system Trash (Recycle Bin on Windows,
// freedesktop.org Trash on Linux, ~/.Trash on macOS).
TrashResult moveToTrash(const QString &path);

// Puts a trashed item back at originalPath and removes the Trash's own
// metadata for it. Fails if originalPath is occupied.
bool restoreFromTrash(const QString &pathInTrash, const QString &originalPath, QString *error = nullptr);

} // namespace fm::platform
