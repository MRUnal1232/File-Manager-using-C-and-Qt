#include "organizerservice.h"

#include "services/fileopsservice.h"

#include <QDir>
#include <QFutureWatcher>
#include <QMap>
#include <QStandardPaths>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

namespace fm::organizer {

OrganizerService::OrganizerService(FileOpsService *ops, const QString &rulesPath, QObject *parent)
    : QObject(parent)
    , m_ops(ops)
    , m_path(rulesPath)
    , m_timer(new QTimer(this))
{
    loadRules(m_path, &m_rules, &m_settings, &m_error);
    connect(m_timer, &QTimer::timeout, this, [this] {
        if (m_running)
            return;
        m_running = true;
        planAsync(m_rules, [this](const QList<PlannedAction> &actions) {
            m_running = false;
            const int n = apply(actions);
            emit runFinished(n, true);
        });
    });
    updateTimer();
}

QString OrganizerService::defaultRulesPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
        .filePath(QStringLiteral("organizer-rules.json"));
}

void OrganizerService::setRules(const QList<Rule> &rules)
{
    m_rules = rules;
    save();
    emit rulesChanged();
}

void OrganizerService::setSettings(const Settings &settings)
{
    m_settings = settings;
    m_settings.intervalMinutes = qBound(1, m_settings.intervalMinutes, 24 * 60);
    save();
    updateTimer();
}

void OrganizerService::save()
{
    saveRules(m_path, m_rules, m_settings, &m_error);
}

void OrganizerService::updateTimer()
{
    if (m_settings.autoRun)
        m_timer->start(m_settings.intervalMinutes * 60 * 1000);
    else
        m_timer->stop();
}

void OrganizerService::planAsync(const QList<Rule> &rules, std::function<void(const QList<PlannedAction> &)> done)
{
    auto *watcher = new QFutureWatcher<QList<PlannedAction>>(this);
    connect(watcher, &QFutureWatcher<QList<PlannedAction>>::finished, this, [watcher, done] {
        done(watcher->result());
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([rules] { return plan(rules); }));
}

int OrganizerService::apply(const QList<PlannedAction> &actions)
{
    // One queued operation per (action, target folder), so the queue stays readable.
    QMap<QPair<int, QString>, QStringList> groups;
    for (const PlannedAction &a : actions)
        groups[{int(a.action), a.targetDir}] << a.source;
    int queued = 0;
    for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
        const auto action = static_cast<Action>(it.key().first);
        const QString &target = it.key().second;
        switch (action) {
        case Action::Trash:
            m_ops->moveToTrash(it.value());
            break;
        case Action::Move:
        case Action::Copy:
            if (!QDir().mkpath(target))
                continue;
            if (action == Action::Move)
                m_ops->move(it.value(), target, ConflictPolicy::AutoRename);
            else
                m_ops->copy(it.value(), target, ConflictPolicy::AutoRename);
            break;
        }
        queued += int(it.value().size());
    }
    return queued;
}

void OrganizerService::runNow()
{
    planAsync(m_rules, [this](const QList<PlannedAction> &actions) { emit runFinished(apply(actions), false); });
}

} // namespace fm::organizer
