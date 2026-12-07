#include "duplicatefinder.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace fm::duplicates {

namespace {

constexpr qint64 kPartialBytes = 64 * 1024;
constexpr qint64 kChunk = 1024 * 1024;

QByteArray hashFile(const QString &path, qint64 maxBytes, const std::atomic_bool *cancel)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    qint64 remaining = maxBytes < 0 ? f.size() : qMin(maxBytes, f.size());
    QByteArray buf;
    while (remaining > 0) {
        if (cancel && *cancel)
            return {};
        buf = f.read(qMin(kChunk, remaining));
        if (buf.isEmpty())
            return {};
        h.addData(buf);
        remaining -= buf.size();
    }
    return h.result().toHex();
}

// Identity of the underlying file, so hard links aren't reported as duplicates.
QByteArray fileIdentity(const QString &path)
{
#if defined(Q_OS_WIN)
    HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(path).utf16()), 0,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return {};
    BY_HANDLE_FILE_INFORMATION info;
    const bool ok = GetFileInformationByHandle(h, &info);
    CloseHandle(h);
    if (!ok)
        return {};
    return QByteArray::number(qulonglong(info.dwVolumeSerialNumber)) + ':'
        + QByteArray::number((qulonglong(info.nFileIndexHigh) << 32) | info.nFileIndexLow);
#else
    struct stat st;
    if (::stat(QFile::encodeName(path).constData(), &st) != 0)
        return {};
    return QByteArray::number(qulonglong(st.st_dev)) + ':' + QByteArray::number(qulonglong(st.st_ino));
#endif
}

} // namespace

QList<DuplicateGroup> findDuplicates(const QStringList &roots, const Options &options,
                                     const std::atomic_bool *cancel,
                                     const std::function<void(const Progress &)> &progress)
{
    Progress p;
    QElapsedTimer tick;
    tick.start();
    auto report = [&](bool force = false) {
        if (progress && (force || tick.elapsed() > 100)) {
            progress(p);
            tick.restart();
        }
    };
    auto cancelled = [cancel] { return cancel && *cancel; };

    // 1. Group by size.
    QHash<qint64, QStringList> bySize;
    QSet<QString> seen;
    QDir::Filters filters = QDir::Files | QDir::NoSymLinks | QDir::System;
    if (options.includeHidden)
        filters |= QDir::Hidden;
    QDir::Filters dirFilters = QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks;
    if (options.includeHidden)
        dirFilters |= QDir::Hidden;

    QStringList stack;
    for (const QString &r : roots)
        stack << QDir::cleanPath(QFileInfo(r).absoluteFilePath());
    while (!stack.isEmpty()) {
        if (cancelled())
            return {};
        const QString dir = stack.takeLast();
        const QDir d(dir);
        for (const QFileInfo &sub : d.entryInfoList(dirFilters))
            if (!options.excludeNames.contains(sub.fileName()))
                stack << sub.absoluteFilePath();
        for (const QFileInfo &fi : d.entryInfoList(filters)) {
            const QString path = fi.absoluteFilePath();
            if (seen.contains(path))
                continue; // overlapping roots
            seen.insert(path);
            ++p.filesSeen;
            if (fi.size() >= options.minSize)
                bySize[fi.size()] << path;
        }
        p.current = dir;
        report();
    }

    // Drop unique sizes and collapse hard links.
    QList<QPair<qint64, QStringList>> candidates;
    for (auto it = bySize.begin(); it != bySize.end(); ++it) {
        if (it.value().size() < 2)
            continue;
        QStringList unique;
        QSet<QByteArray> ids;
        for (const QString &path : std::as_const(it.value())) {
            const QByteArray id = fileIdentity(path);
            if (id.isEmpty() || !ids.contains(id)) {
                ids.insert(id);
                unique << path;
            }
        }
        if (unique.size() >= 2) {
            candidates.append({it.key(), unique});
            p.candidates += unique.size();
        }
    }

    // 2 + 3. Partial hash, then full hash where the partial hash collides.
    QList<DuplicateGroup> groups;
    for (const auto &[size, paths] : std::as_const(candidates)) {
        p.stage = Progress::PartialHash;
        QHash<QByteArray, QStringList> byPartial;
        for (const QString &path : paths) {
            if (cancelled())
                return {};
            p.current = path;
            const QByteArray h = hashFile(path, kPartialBytes, cancel);
            if (!h.isEmpty())
                byPartial[h] << path;
            ++p.hashed;
            report();
        }
        for (auto it = byPartial.cbegin(); it != byPartial.cend(); ++it) {
            if (it.value().size() < 2)
                continue;
            QHash<QByteArray, QStringList> byFull;
            if (size <= kPartialBytes) {
                byFull.insert(it.key(), it.value()); // partial hash already covered the whole file
            } else {
                p.stage = Progress::FullHash;
                for (const QString &path : it.value()) {
                    if (cancelled())
                        return {};
                    p.current = path;
                    report();
                    const QByteArray h = hashFile(path, -1, cancel);
                    if (!h.isEmpty())
                        byFull[h] << path;
                }
            }
            for (auto f = byFull.cbegin(); f != byFull.cend(); ++f) {
                if (f.value().size() >= 2) {
                    DuplicateGroup g;
                    g.size = size;
                    g.hash = f.key();
                    g.paths = f.value();
                    g.paths.sort();
                    groups << g;
                }
            }
        }
    }

    std::sort(groups.begin(), groups.end(), [](const DuplicateGroup &a, const DuplicateGroup &b) {
        return a.wastedBytes() != b.wastedBytes() ? a.wastedBytes() > b.wastedBytes() : a.paths < b.paths;
    });
    p.stage = Progress::Done;
    p.current.clear();
    report(true);
    return groups;
}

bool replaceWithHardLink(const QString &keeper, const QString &duplicate, QString *error)
{
    auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };
    const QFileInfo dupInfo(duplicate);
    if (!QFileInfo(keeper).isFile() || !dupInfo.isFile())
        return fail(QStringLiteral("Both items must be files"));
    // Create the link beside the duplicate, then swap it in, so a failure
    // never leaves the duplicate missing.
    QString tmp = dupInfo.absoluteFilePath() + QStringLiteral(".fmlink");
    for (int i = 1; QFileInfo::exists(tmp); ++i)
        tmp = dupInfo.absoluteFilePath() + QStringLiteral(".fmlink%1").arg(i);
#if defined(Q_OS_WIN)
    if (!CreateHardLinkW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(tmp).utf16()),
                         reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(keeper).utf16()), nullptr))
        return fail(QStringLiteral("Could not create hard link (files must be on the same NTFS drive)"));
#else
    if (::link(QFile::encodeName(keeper).constData(), QFile::encodeName(tmp).constData()) != 0)
        return fail(QStringLiteral("Could not create hard link (files must be on the same drive)"));
#endif
    if (!QFile::remove(duplicate)) {
        QFile::remove(tmp);
        return fail(QStringLiteral("Could not remove the duplicate"));
    }
    if (!QFile::rename(tmp, duplicate))
        return fail(QStringLiteral("Hard link created as %1 but could not be renamed").arg(tmp));
    return true;
}

} // namespace fm::duplicates
