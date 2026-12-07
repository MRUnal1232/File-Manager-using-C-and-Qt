#include "searchquery.h"

#include <QDir>
#include <QRegularExpression>

namespace fm::search {

bool SearchQuery::isEmpty() const
{
    return terms.isEmpty() && minSize < 0 && maxSize < 0 && extensions.isEmpty() && !foldersOnly
        && !filesOnly && !modifiedAfter.isValid() && !modifiedBefore.isValid() && under.isEmpty();
}

qint64 parseSize(const QString &text)
{
    static const QRegularExpression re(QStringLiteral("^\\s*(\\d+(?:\\.\\d+)?)\\s*([kmgt]?)(?:i?b)?\\s*$"),
                                       QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(text);
    if (!m.hasMatch())
        return -1;
    double value = m.captured(1).toDouble();
    const QString unit = m.captured(2).toLower();
    const int power = unit.isEmpty() ? 0 : QStringLiteral("kmgt").indexOf(unit) + 1;
    for (int i = 0; i < power; ++i)
        value *= 1024.0;
    return qint64(value);
}

QStringList extensionsForCategory(const QString &category)
{
    const QString c = category.toLower();
    if (c == QLatin1String("image") || c == QLatin1String("images") || c == QLatin1String("picture"))
        return {QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("gif"),
                QStringLiteral("bmp"), QStringLiteral("webp"), QStringLiteral("svg"), QStringLiteral("tif"),
                QStringLiteral("tiff"), QStringLiteral("heic"), QStringLiteral("ico"), QStringLiteral("raw")};
    if (c == QLatin1String("video") || c == QLatin1String("videos") || c == QLatin1String("movie"))
        return {QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("avi"), QStringLiteral("mov"),
                QStringLiteral("wmv"), QStringLiteral("webm"), QStringLiteral("flv"), QStringLiteral("m4v")};
    if (c == QLatin1String("audio") || c == QLatin1String("music"))
        return {QStringLiteral("mp3"), QStringLiteral("wav"), QStringLiteral("flac"), QStringLiteral("aac"),
                QStringLiteral("ogg"), QStringLiteral("m4a"), QStringLiteral("wma"), QStringLiteral("opus")};
    if (c == QLatin1String("document") || c == QLatin1String("documents") || c == QLatin1String("doc"))
        return {QStringLiteral("pdf"), QStringLiteral("doc"), QStringLiteral("docx"), QStringLiteral("xls"),
                QStringLiteral("xlsx"), QStringLiteral("ppt"), QStringLiteral("pptx"), QStringLiteral("odt"),
                QStringLiteral("ods"), QStringLiteral("odp"), QStringLiteral("txt"), QStringLiteral("rtf"),
                QStringLiteral("md"), QStringLiteral("csv")};
    if (c == QLatin1String("archive") || c == QLatin1String("archives") || c == QLatin1String("zip"))
        return {QStringLiteral("zip"), QStringLiteral("rar"), QStringLiteral("7z"), QStringLiteral("tar"),
                QStringLiteral("gz"), QStringLiteral("bz2"), QStringLiteral("xz"), QStringLiteral("iso")};
    if (c == QLatin1String("code") || c == QLatin1String("source"))
        return {QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("cpp"), QStringLiteral("hpp"),
                QStringLiteral("cc"), QStringLiteral("py"), QStringLiteral("js"), QStringLiteral("ts"),
                QStringLiteral("java"), QStringLiteral("cs"), QStringLiteral("rs"), QStringLiteral("go"),
                QStringLiteral("html"), QStringLiteral("css"), QStringLiteral("json"), QStringLiteral("xml"),
                QStringLiteral("sh"), QStringLiteral("sql"), QStringLiteral("kt"), QStringLiteral("swift")};
    return {};
}

namespace {

QStringList tokenize(const QString &text)
{
    // Split on whitespace, keeping "quoted phrases" and key:"quoted values" together.
    QStringList tokens;
    QString current;
    bool quoted = false;
    for (const QChar ch : text) {
        if (ch == QLatin1Char('"')) {
            quoted = !quoted;
            continue;
        }
        if (ch.isSpace() && !quoted) {
            if (!current.isEmpty())
                tokens << current;
            current.clear();
        } else {
            current += ch;
        }
    }
    if (!current.isEmpty())
        tokens << current;
    return tokens;
}

bool parseRelativeAge(const QString &v, const QDateTime &now, QDateTime *out)
{
    static const QRegularExpression re(QStringLiteral("^(\\d+)\\s*([hdwmy])$"), QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(v);
    if (!m.hasMatch())
        return false;
    const int n = m.captured(1).toInt();
    const QChar unit = m.captured(2).toLower().at(0);
    switch (unit.toLatin1()) {
    case 'h': *out = now.addSecs(-3600LL * n); break;
    case 'd': *out = now.addDays(-n); break;
    case 'w': *out = now.addDays(-7LL * n); break;
    case 'm': *out = now.addMonths(-n); break;
    case 'y': *out = now.addYears(-n); break;
    default: return false;
    }
    return true;
}

QDateTime parseDate(const QString &v)
{
    QDate d = QDate::fromString(v, Qt::ISODate);
    if (!d.isValid())
        d = QDate::fromString(v, QStringLiteral("dd/MM/yyyy"));
    return d.isValid() ? d.startOfDay() : QDateTime();
}

} // namespace

SearchQuery parseQuery(const QString &text, const QDateTime &now)
{
    SearchQuery q;
    for (const QString &token : tokenize(text)) {
        const int colon = token.indexOf(QLatin1Char(':'));
        // Windows paths like C:\x are search terms, not filters.
        const QString key = colon > 1 ? token.left(colon).toLower() : QString();
        const QString value = colon > 1 ? token.mid(colon + 1) : QString();

        if (key == QLatin1String("size")) {
            if (value.contains(QLatin1String(".."))) {
                const QStringList parts = value.split(QStringLiteral(".."));
                q.minSize = parseSize(parts.value(0));
                q.maxSize = parseSize(parts.value(1));
            } else if (value.startsWith(QLatin1Char('>'))) {
                q.minSize = parseSize(value.mid(value.startsWith(QLatin1String(">=")) ? 2 : 1));
            } else if (value.startsWith(QLatin1Char('<'))) {
                q.maxSize = parseSize(value.mid(value.startsWith(QLatin1String("<=")) ? 2 : 1));
            } else {
                // "size:10MB" = roughly that size (±10 %)
                const qint64 s = parseSize(value);
                if (s >= 0) {
                    q.minSize = s - s / 10;
                    q.maxSize = s + s / 10;
                }
            }
            if ((value.startsWith(QLatin1Char('>')) && q.minSize < 0)
                || (value.startsWith(QLatin1Char('<')) && q.maxSize < 0)
                || (q.minSize < 0 && q.maxSize < 0))
                q.errors << token;
        } else if (key == QLatin1String("type") || key == QLatin1String("ext")) {
            for (QString v : value.toLower().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                if (v.startsWith(QLatin1Char('.')))
                    v.remove(0, 1);
                if (key == QLatin1String("type") && (v == QLatin1String("folder") || v == QLatin1String("dir"))) {
                    q.foldersOnly = true;
                } else if (key == QLatin1String("type") && v == QLatin1String("file")) {
                    q.filesOnly = true;
                } else {
                    const QStringList cat = key == QLatin1String("type") ? extensionsForCategory(v) : QStringList();
                    q.extensions << (cat.isEmpty() ? QStringList{v} : cat);
                }
            }
        } else if (key == QLatin1String("modified") || key == QLatin1String("date")) {
            QDateTime t;
            if (parseRelativeAge(value, now, &t)) {
                q.modifiedAfter = t;
            } else if (value.startsWith(QLatin1Char('>')) && (t = parseDate(value.mid(1))).isValid()) {
                q.modifiedAfter = t;
            } else if (value.startsWith(QLatin1Char('<')) && (t = parseDate(value.mid(1))).isValid()) {
                q.modifiedBefore = t;
            } else if ((t = parseDate(value)).isValid()) {
                q.modifiedAfter = t;
                q.modifiedBefore = t.addDays(1);
            } else {
                q.errors << token;
            }
        } else if (key == QLatin1String("in")) {
            q.under = QDir::cleanPath(QDir::fromNativeSeparators(value));
        } else {
            q.terms << token.toLower();
        }
    }
    q.extensions.removeDuplicates();
    return q;
}

} // namespace fm::search
