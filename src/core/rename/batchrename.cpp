#include "batchrename.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace fm::rename {

namespace {

Qt::CaseSensitivity fsCase()
{
#if defined(Q_OS_WIN) || defined(Q_OS_DARWIN)
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

QString key(const QString &path)
{
    return fsCase() == Qt::CaseInsensitive ? path.toLower() : path;
}

// Splits "archive.tar.gz" -> ("archive.tar", "gz"); folders and dotfiles have no extension.
void splitName(const QFileInfo &fi, QString *base, QString *ext)
{
    const QString name = fi.fileName();
    const int dot = int(name.lastIndexOf(QLatin1Char('.')));
    if (fi.isDir() || dot <= 0) {
        *base = name;
        ext->clear();
    } else {
        *base = name.left(dot);
        *ext = name.mid(dot + 1);
    }
}

QString titleCase(const QString &s)
{
    QString out = s.toLower();
    bool startOfWord = true;
    for (QChar &c : out) {
        if (c.isLetter()) {
            if (startOfWord)
                c = c.toUpper();
            startOfWord = false;
        } else {
            startOfWord = c.isSpace() || c == QLatin1Char('_') || c == QLatin1Char('-') || c == QLatin1Char('.');
        }
    }
    return out;
}

QString expandTemplate(const QString &pattern, const QString &name, const QString &ext, int counter,
                       const QFileInfo &fi)
{
    static const QRegularExpression token(QStringLiteral("\\{(name|ext|n|date|parent)(?::(\\d+))?\\}"));
    QString out;
    qsizetype last = 0;
    auto it = token.globalMatch(pattern);
    while (it.hasNext()) {
        const auto m = it.next();
        out += pattern.mid(last, m.capturedStart() - last);
        const QString t = m.captured(1);
        if (t == QLatin1String("name"))
            out += name;
        else if (t == QLatin1String("ext"))
            out += ext;
        else if (t == QLatin1String("n"))
            out += QStringLiteral("%1").arg(counter, m.captured(2).toInt(), 10, QLatin1Char('0'));
        else if (t == QLatin1String("date"))
            out += fi.lastModified().date().toString(Qt::ISODate);
        else if (t == QLatin1String("parent"))
            out += fi.dir().dirName();
        last = m.capturedEnd();
    }
    out += pattern.mid(last);
    return out;
}

} // namespace

QString validateFileName(const QString &name)
{
    if (name.trimmed().isEmpty())
        return QStringLiteral("Name is empty");
    if (name == QLatin1String(".") || name == QLatin1String(".."))
        return QStringLiteral("Invalid name");
    if (name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) || name.contains(QChar(0)))
        return QStringLiteral("Name contains / or \\");
#if defined(Q_OS_WIN)
    static const QRegularExpression bad(QStringLiteral("[<>:\"|?*\\x00-\\x1f]"));
    if (name.contains(bad))
        return QStringLiteral("Name contains a character Windows does not allow (< > : \" | ? *)");
    if (name.endsWith(QLatin1Char(' ')) || name.endsWith(QLatin1Char('.')))
        return QStringLiteral("Name ends with a space or dot");
    static const QRegularExpression reserved(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\\..*)?$"),
                                             QRegularExpression::CaseInsensitiveOption);
    if (reserved.match(name).hasMatch())
        return QStringLiteral("Reserved name on Windows");
#endif
    if (name.size() > 255)
        return QStringLiteral("Name is too long");
    return {};
}

QList<Preview> computeRenames(const QStringList &paths, const Options &options)
{
    QList<Preview> result;
    QRegularExpression re;
    QString regexError;
    if (options.regex && !options.find.isEmpty()) {
        re = QRegularExpression(options.find, options.caseSensitive ? QRegularExpression::NoPatternOption
                                                                    : QRegularExpression::CaseInsensitiveOption);
        if (!re.isValid())
            regexError = QStringLiteral("Invalid regular expression: %1").arg(re.errorString());
    }

    int counter = options.start;
    for (const QString &path : paths) {
        const QFileInfo fi(path);
        Preview p;
        p.path = fi.absoluteFilePath();
        p.oldName = fi.fileName();

        QString base, ext;
        splitName(fi, &base, &ext);
        if (!options.keepExtension)
            base = p.oldName; // operate on the full name; {ext} still available

        QString name = base;
        if (!options.find.isEmpty()) {
            if (options.regex) {
                if (regexError.isEmpty())
                    name.replace(re, options.replace);
            } else {
                name.replace(options.find, options.replace,
                             options.caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
            }
        }
        name = expandTemplate(options.pattern.isEmpty() ? QStringLiteral("{name}") : options.pattern, name, ext,
                              counter, fi);
        counter += options.step;

        switch (options.caseChange) {
        case CaseChange::Lower: name = name.toLower(); break;
        case CaseChange::Upper: name = name.toUpper(); break;
        case CaseChange::Title: name = titleCase(name); break;
        case CaseChange::None: break;
        }
        if (options.keepExtension && !ext.isEmpty())
            name += QLatin1Char('.') + ext;

        p.newName = name;
        p.error = regexError.isEmpty() ? validateFileName(name) : regexError;
        result << p;
    }

    // Clashes: within the batch, and with files outside the batch.
    QSet<QString> batchPaths;
    for (const Preview &p : result)
        batchPaths.insert(key(p.path));
    QHash<QString, int> firstUse;
    for (int i = 0; i < result.size(); ++i) {
        Preview &p = result[i];
        if (!p.error.isEmpty())
            continue;
        const QString target = QFileInfo(p.path).dir().filePath(p.newName);
        const QString k = key(target);
        if (firstUse.contains(k)) {
            p.error = QStringLiteral("Same new name as \"%1\"").arg(result.at(firstUse.value(k)).oldName);
            continue;
        }
        firstUse.insert(k, i);
        const bool caseOnly = key(p.path) == k;
        if (!caseOnly && QFileInfo::exists(target) && !batchPaths.contains(k))
            p.error = QStringLiteral("\"%1\" already exists").arg(p.newName);
    }
    return result;
}

bool hasErrors(const QList<Preview> &previews)
{
    for (const Preview &p : previews)
        if (!p.error.isEmpty())
            return true;
    return false;
}

} // namespace fm::rename
