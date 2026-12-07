#pragma once

#include <QByteArray>
#include <QList>
#include <QStringList>

#include <atomic>
#include <functional>

namespace fm::duplicates {

struct DuplicateGroup
{
    qint64 size = 0;           // size of one copy
    QByteArray hash;           // SHA-256 of the content (hex)
    QStringList paths;         // 2 or more identical files
    qint64 wastedBytes() const { return size * (paths.size() - 1); }
};

struct Options
{
    qint64 minSize = 1;        // skip empty files by default
    bool includeHidden = false;
    QStringList excludeNames = {QStringLiteral(".git"), QStringLiteral("node_modules")};
};

struct Progress
{
    enum Stage { Scanning, PartialHash, FullHash, Done } stage = Scanning;
    qint64 filesSeen = 0;
    qint64 candidates = 0;     // files that share a size with another file
    qint64 hashed = 0;
    QString current;
};

// Finds files with identical content below roots:
//   1. group by exact size (cheap, from directory listings)
//   2. within a size group, hash the first 64 KiB to split obvious non-matches
//   3. confirm with a full SHA-256 of the remaining candidates
// Hard links to the same file count once. Groups are sorted by wasted space.
QList<DuplicateGroup> findDuplicates(const QStringList &roots, const Options &options = {},
                                     const std::atomic_bool *cancel = nullptr,
                                     const std::function<void(const Progress &)> &progress = {});

// Replaces `duplicate` with a hard link to `keeper` (same volume only).
bool replaceWithHardLink(const QString &keeper, const QString &duplicate, QString *error = nullptr);

} // namespace fm::duplicates
