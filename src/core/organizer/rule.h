#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QStringList>

namespace fm::organizer {

enum class Action { Move, Copy, Trash };

// One organiser rule, e.g. "move *.pdf from Downloads to Documents/PDFs
// after 3 days". The target folder may be relative to the source folder and
// may contain tokens: {year} {month} {ext} {type} (Images, Videos, Audio,
// Documents, Archives, Code or Other).
struct Rule
{
    QString id;
    QString name;
    bool enabled = true;
    QString sourceDir;
    QStringList patterns{QStringLiteral("*")}; // wildcards, any may match, case-insensitive
    bool includeSubfolders = false;
    int olderThanDays = 0;   // 0 = any age
    qint64 minSize = 0;      // bytes
    Action action = Action::Move;
    QString targetDir;       // unused for Trash

    QString summary() const;
    QString validate() const; // empty if usable
    QJsonObject toJson() const;
    static Rule fromJson(const QJsonObject &o);
    static QString newId();
};

struct PlannedAction
{
    QString ruleId;
    QString ruleName;
    Action action = Action::Move;
    QString source;
    QString targetDir; // resolved, absolute
};

// Works out what the enabled rules would do right now. Reads the disk but
// changes nothing (this is the dry run). A file is handled by the first
// rule that matches it.
QList<PlannedAction> plan(const QList<Rule> &rules, const QDateTime &now = QDateTime::currentDateTime());

QString categoryFor(const QString &extension);
QString resolveTarget(const Rule &rule, const QString &filePath);

struct Settings
{
    bool autoRun = false;
    int intervalMinutes = 60;
};

bool loadRules(const QString &path, QList<Rule> *rules, Settings *settings, QString *error = nullptr);
bool saveRules(const QString &path, const QList<Rule> &rules, const Settings &settings, QString *error = nullptr);

QString toString(Action action);

} // namespace fm::organizer
