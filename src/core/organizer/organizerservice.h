#pragma once

#include "rule.h"

#include <QObject>

#include <functional>

class QTimer;

namespace fm {
class FileOpsService;

namespace organizer {

// Owns the organiser rules, saves them as JSON, runs them through the
// file-operation queue (so every run shows progress and can be undone),
// and optionally runs them on a timer.
class OrganizerService : public QObject
{
    Q_OBJECT
public:
    OrganizerService(FileOpsService *ops, const QString &rulesPath, QObject *parent = nullptr);

    static QString defaultRulesPath();

    QList<Rule> rules() const { return m_rules; }
    void setRules(const QList<Rule> &rules);
    Settings settings() const { return m_settings; }
    void setSettings(const Settings &settings);
    QString lastError() const { return m_error; }

    // Dry run on a worker thread; callback runs on this object's thread.
    void planAsync(const QList<Rule> &rules, std::function<void(const QList<PlannedAction> &)> done);

    // Queues the actions on FileOpsService. Returns the number of files queued.
    int apply(const QList<PlannedAction> &actions);
    void runNow(); // plan + apply the saved enabled rules

signals:
    void rulesChanged();
    void runFinished(int filesQueued, bool automatic);

private:
    void save();
    void updateTimer();

    FileOpsService *m_ops;
    QString m_path;
    QList<Rule> m_rules;
    Settings m_settings;
    QTimer *m_timer;
    QString m_error;
    bool m_running = false;
};

} // namespace organizer
} // namespace fm
