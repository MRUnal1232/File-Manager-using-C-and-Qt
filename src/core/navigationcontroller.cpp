#include "navigationcontroller.h"

#include <QDir>
#include <QFileInfo>

namespace fm {

NavigationController::NavigationController(QObject *parent)
    : QObject(parent)
{
}

QString NavigationController::normalize(const QString &path)
{
    if (path.isEmpty())
        return {};
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool NavigationController::canGoUp() const
{
    return !m_current.isEmpty() && !QDir(m_current).isRoot();
}

bool NavigationController::navigateTo(const QString &path)
{
    const QString target = normalize(path);
    const QFileInfo fi(target);
    if (target.isEmpty() || !fi.exists() || !fi.isDir())
        return false;
    if (target == m_current)
        return true;

    if (!m_current.isEmpty()) {
        m_back.append(m_current);
        while (m_back.size() > m_maxHistory)
            m_back.removeFirst();
    }
    m_forward.clear();
    setCurrent(target);
    return true;
}

void NavigationController::back()
{
    // Skip entries that were deleted since we visited them.
    while (!m_back.isEmpty()) {
        const QString target = m_back.takeLast();
        if (QFileInfo(target).isDir()) {
            m_forward.append(m_current);
            setCurrent(target);
            return;
        }
    }
    emit historyChanged();
}

void NavigationController::forward()
{
    while (!m_forward.isEmpty()) {
        const QString target = m_forward.takeLast();
        if (QFileInfo(target).isDir()) {
            m_back.append(m_current);
            setCurrent(target);
            return;
        }
    }
    emit historyChanged();
}

void NavigationController::up()
{
    if (!canGoUp())
        return;
    QDir dir(m_current);
    if (dir.cdUp())
        navigateTo(dir.absolutePath());
}

void NavigationController::home()
{
    navigateTo(QDir::homePath());
}

void NavigationController::setCurrent(const QString &path)
{
    m_current = path;
    m_recent.removeAll(path);
    m_recent.prepend(path);
    while (m_recent.size() > kMaxRecent)
        m_recent.removeLast();
    emit currentPathChanged(m_current);
    emit historyChanged();
}

} // namespace fm
