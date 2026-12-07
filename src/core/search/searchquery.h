#pragma once

#include <QDateTime>
#include <QStringList>

namespace fm::search {

// Parsed form of a query such as:  report size:>100MB type:pdf modified:7d
//   words            all must appear in the file name (case-insensitive)
//   "two words"      quoted phrase
//   size:>10MB  size:<1k  size:1MB..2GB
//   type:pdf  type:image|video|audio|document|archive|code|folder
//   ext:cpp           same as type: for one extension
//   modified:7d  modified:2w  modified:3m  modified:1y  modified:>2026-01-31  modified:<2026-06-01
//   in:path           only below this folder
struct SearchQuery
{
    QStringList terms;           // lower-case
    qint64 minSize = -1;
    qint64 maxSize = -1;
    QStringList extensions;      // lower-case, no dot
    bool foldersOnly = false;
    bool filesOnly = false;
    QDateTime modifiedAfter;
    QDateTime modifiedBefore;
    QString under;               // folder restriction
    QStringList errors;          // unrecognised filters

    bool isEmpty() const;
};

SearchQuery parseQuery(const QString &text, const QDateTime &now = QDateTime::currentDateTime());

// "100MB" -> 104857600, "1.5k" -> 1536. Returns -1 if invalid.
qint64 parseSize(const QString &text);

QStringList extensionsForCategory(const QString &category);

} // namespace fm::search
