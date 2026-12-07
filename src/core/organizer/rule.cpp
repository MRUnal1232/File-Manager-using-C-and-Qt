#include "rule.h"

#include "search/searchquery.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

namespace fm::organizer {

namespace {

QList<QRegularExpression> compilePatterns(const QStringList &patterns)
{
    QList<QRegularExpression> res;
    for (QString p : patterns) {
        p = p.trimmed();
        if (p.isEmpty())
            continue;
        res << QRegularExpression(QRegularExpression::wildcardToRegularExpression(p),
                                  QRegularExpression::CaseInsensitiveOption);
    }
    return res;
}

QString cleanAbs(const QString &p)
{
    return QDir::cleanPath(QFileInfo(p).absoluteFilePath());
}

bool isInside(const QString &path, const QString &dir)
{
#if defined(Q_OS_WIN) || defined(Q_OS_DARWIN)
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    return path.compare(dir, cs) == 0 || path.startsWith(dir.endsWith(QLatin1Char('/')) ? dir : dir + QLatin1Char('/'), cs);
}

} // namespace

QString toString(Action action)
{
    switch (action) {
    case Action::Move: return QStringLiteral("Move");
    case Action::Copy: return QStringLiteral("Copy");
    case Action::Trash: return QStringLiteral("Move to Trash");
    }
    return {};
}

QString Rule::newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString Rule::summary() const
{
    const QString what = patterns.join(QStringLiteral(", "));
    const QString from = QDir(sourceDir).dirName().isEmpty() ? QDir::toNativeSeparators(sourceDir) : QDir(sourceDir).dirName();
    QString s;
    switch (action) {
    case Action::Move: s = QStringLiteral("Move %1 from %2 to %3").arg(what, from, QDir::toNativeSeparators(targetDir)); break;
    case Action::Copy: s = QStringLiteral("Copy %1 from %2 to %3").arg(what, from, QDir::toNativeSeparators(targetDir)); break;
    case Action::Trash: s = QStringLiteral("Move %1 from %2 to Trash").arg(what, from); break;
    }
    if (olderThanDays > 0)
        s += QStringLiteral(" after %1 day%2").arg(olderThanDays).arg(olderThanDays == 1 ? QString() : QStringLiteral("s"));
    return s;
}

QString Rule::validate() const
{
    if (sourceDir.trimmed().isEmpty())
        return QStringLiteral("Choose a source folder");
    if (!QFileInfo(sourceDir).isDir())
        return QStringLiteral("Source folder does not exist");
    if (compilePatterns(patterns).isEmpty())
        return QStringLiteral("Add at least one file pattern, e.g. *.pdf");
    if (action != Action::Trash && targetDir.trimmed().isEmpty())
        return QStringLiteral("Choose a target folder");
    if (olderThanDays < 0 || minSize < 0)
        return QStringLiteral("Age and size must not be negative");
    return {};
}

QJsonObject Rule::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("enabled")] = enabled;
    o[QStringLiteral("source")] = sourceDir;
    o[QStringLiteral("patterns")] = QJsonArray::fromStringList(patterns);
    o[QStringLiteral("subfolders")] = includeSubfolders;
    o[QStringLiteral("olderThanDays")] = olderThanDays;
    o[QStringLiteral("minSize")] = double(minSize);
    o[QStringLiteral("action")] = action == Action::Move ? QStringLiteral("move")
                                  : action == Action::Copy ? QStringLiteral("copy")
                                                           : QStringLiteral("trash");
    o[QStringLiteral("target")] = targetDir;
    return o;
}

Rule Rule::fromJson(const QJsonObject &o)
{
    Rule r;
    r.id = o.value(QStringLiteral("id")).toString();
    if (r.id.isEmpty())
        r.id = newId();
    r.name = o.value(QStringLiteral("name")).toString();
    r.enabled = o.value(QStringLiteral("enabled")).toBool(true);
    r.sourceDir = o.value(QStringLiteral("source")).toString();
    r.patterns.clear();
    for (const auto &v : o.value(QStringLiteral("patterns")).toArray())
        r.patterns << v.toString();
    if (r.patterns.isEmpty())
        r.patterns << QStringLiteral("*");
    r.includeSubfolders = o.value(QStringLiteral("subfolders")).toBool();
    r.olderThanDays = o.value(QStringLiteral("olderThanDays")).toInt();
    r.minSize = qint64(o.value(QStringLiteral("minSize")).toDouble());
    const QString a = o.value(QStringLiteral("action")).toString();
    r.action = a == QLatin1String("copy") ? Action::Copy : a == QLatin1String("trash") ? Action::Trash : Action::Move;
    r.targetDir = o.value(QStringLiteral("target")).toString();
    return r;
}

QString categoryFor(const QString &extension)
{
    static const QList<QPair<QString, QString>> categories = {
        {QStringLiteral("image"), QStringLiteral("Images")},   {QStringLiteral("video"), QStringLiteral("Videos")},
        {QStringLiteral("audio"), QStringLiteral("Audio")},    {QStringLiteral("document"), QStringLiteral("Documents")},
        {QStringLiteral("archive"), QStringLiteral("Archives")}, {QStringLiteral("code"), QStringLiteral("Code")},
    };
    const QString ext = extension.toLower();
    for (const auto &[key, label] : categories)
        if (search::extensionsForCategory(key).contains(ext))
            return label;
    return QStringLiteral("Other");
}

QString resolveTarget(const Rule &rule, const QString &filePath)
{
    const QFileInfo fi(filePath);
    QString t = rule.targetDir;
    const QDate d = fi.lastModified().date();
    t.replace(QLatin1String("{year}"), QString::number(d.year()));
    t.replace(QLatin1String("{month}"), QStringLiteral("%1").arg(d.month(), 2, 10, QLatin1Char('0')));
    t.replace(QLatin1String("{ext}"), fi.suffix().isEmpty() ? QStringLiteral("no-extension") : fi.suffix().toLower());
    t.replace(QLatin1String("{type}"), categoryFor(fi.suffix()));
    t = QDir::fromNativeSeparators(t);
    if (QDir::isRelativePath(t))
        t = QDir(rule.sourceDir).filePath(t);
    return QDir::cleanPath(t);
}

QList<PlannedAction> plan(const QList<Rule> &rules, const QDateTime &now)
{
    QList<PlannedAction> actions;
    QSet<QString> claimed;
    for (const Rule &rule : rules) {
        if (!rule.enabled || !rule.validate().isEmpty())
            continue;
        const QString source = cleanAbs(rule.sourceDir);
        const QList<QRegularExpression> patterns = compilePatterns(rule.patterns);

        QDirIterator it(source, QDir::Files | QDir::NoSymLinks,
                        rule.includeSubfolders ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
        while (it.hasNext()) {
            it.next();
            const QFileInfo fi = it.fileInfo();
            const QString path = cleanAbs(fi.absoluteFilePath());
            if (claimed.contains(path))
                continue;
            bool match = false;
            for (const QRegularExpression &re : patterns)
                if (re.match(fi.fileName()).hasMatch()) {
                    match = true;
                    break;
                }
            if (!match)
                continue;
            if (rule.olderThanDays > 0 && fi.lastModified() > now.addDays(-rule.olderThanDays))
                continue;
            if (rule.minSize > 0 && fi.size() < rule.minSize)
                continue;

            PlannedAction a;
            a.ruleId = rule.id;
            a.ruleName = rule.name.isEmpty() ? rule.summary() : rule.name;
            a.action = rule.action;
            a.source = path;
            if (rule.action != Action::Trash) {
                a.targetDir = resolveTarget(rule, path);
                // Already where it belongs (or somewhere below it): leave it.
                if (isInside(QDir::cleanPath(fi.absolutePath()), a.targetDir))
                    continue;
            }
            claimed.insert(path);
            actions << a;
        }
    }
    return actions;
}

bool loadRules(const QString &path, QList<Rule> *rules, Settings *settings, QString *error)
{
    rules->clear();
    *settings = Settings();
    QFile f(path);
    if (!f.exists())
        return true; // nothing saved yet
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error)
            *error = parseError.errorString();
        return false;
    }
    const QJsonObject root = doc.object();
    for (const auto &v : root.value(QStringLiteral("rules")).toArray())
        rules->append(Rule::fromJson(v.toObject()));
    settings->autoRun = root.value(QStringLiteral("autoRun")).toBool();
    settings->intervalMinutes = qBound(1, root.value(QStringLiteral("intervalMinutes")).toInt(60), 24 * 60);
    return true;
}

bool saveRules(const QString &path, const QList<Rule> &rules, const Settings &settings, QString *error)
{
    QJsonArray arr;
    for (const Rule &r : rules)
        arr.append(r.toJson());
    QJsonObject root;
    root[QStringLiteral("version")] = 1;
    root[QStringLiteral("autoRun")] = settings.autoRun;
    root[QStringLiteral("intervalMinutes")] = settings.intervalMinutes;
    root[QStringLiteral("rules")] = arr;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path); // atomic: never leaves a half-written rules file
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}

} // namespace fm::organizer
