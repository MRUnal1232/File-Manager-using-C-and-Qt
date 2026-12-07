#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace fm::rename {

enum class CaseChange { None, Lower, Upper, Title };

// How new names are built, in this order:
//   1. find/replace on the base name (plain text or regular expression,
//      replacement may use \1 \2 … for regex groups)
//   2. the template, where tokens are expanded:
//        {name}   result of step 1        {ext}    original extension
//        {n}      counter                  {n:3}    counter padded to 3 digits
//        {date}   modified date yyyy-MM-dd {parent} name of the containing folder
//   3. case change
// The original extension is kept unless keepExtension is false.
struct Options
{
    QString find;
    QString replace;
    bool regex = false;
    bool caseSensitive = false;
    QString pattern = QStringLiteral("{name}");
    int start = 1;
    int step = 1;
    CaseChange caseChange = CaseChange::None;
    bool keepExtension = true;
};

struct Preview
{
    QString path;     // current full path
    QString oldName;
    QString newName;
    QString error;    // empty if this rename is fine
    bool changed() const { return oldName != newName; }
};

// Computes the new names (in the given order) and flags problems: invalid
// names, two items getting the same name, or a clash with an existing file
// that is not part of the batch. Never touches the disk except to read.
QList<Preview> computeRenames(const QStringList &paths, const Options &options);

bool hasErrors(const QList<Preview> &previews);

// Validates a single file name for the current platform. Returns an error
// message or an empty string.
QString validateFileName(const QString &name);

} // namespace fm::rename
