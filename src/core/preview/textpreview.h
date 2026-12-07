#pragma once

#include <QByteArray>
#include <QString>

// Loads the start of a file for the preview pane and decides whether it is
// text. QtCore only so it can run on a worker thread and be unit-tested.
namespace fm::preview {

enum class Kind { Text, Binary, Unreadable };

struct TextPreview
{
    Kind kind = Kind::Unreadable;
    QString text;
    bool truncated = false;
    qint64 size = 0;
    QString language; // see languageForFile()
    QString error;
};

constexpr qint64 kDefaultMaxBytes = 256 * 1024;

TextPreview loadText(const QString &path, qint64 maxBytes = kDefaultMaxBytes);

// Heuristic: valid UTF-8/UTF-16 (BOM) without NUL bytes, or few control bytes.
bool looksLikeText(const QByteArray &sample);

// "cpp", "python", "javascript", "json", "shell", "cmake", "markdown",
// "xml", "css", "sql", "java", "csharp", "rust", "go", or "plain".
QString languageForFile(const QString &fileName);

} // namespace fm::preview
