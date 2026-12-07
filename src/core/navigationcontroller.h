#pragma once

#include <QObject>
#include <QStringList>

namespace fm {

// Owns the "where am I" state of one pane: current folder, back/forward
// history stacks and recently visited locations. Pure QtCore so it can be
// unit-tested without a GUI.
class NavigationController : public QObject
{
    Q_OBJECT
public:
    explicit NavigationController(QObject *parent = nullptr);

    QString currentPath() const { return m_current; }
    bool canGoBack() const { return !m_back.isEmpty(); }
    bool canGoForward() const { return !m_forward.isEmpty(); }
    bool canGoUp() const;

    QStringList backHistory() const { return m_back; }
    QStringList forwardHistory() const { return m_forward; }
    QStringList recentLocations() const { return m_recent; }

    void setMaxHistory(int max) { m_maxHistory = qMax(1, max); }

    static QString normalize(const QString &path);

public slots:
    // Returns false (and changes nothing) if path is not an existing directory.
    bool navigateTo(const QString &path);
    void back();
    void forward();
    void up();
    void home();

signals:
    void currentPathChanged(const QString &path);
    void historyChanged();

private:
    void setCurrent(const QString &path);

    QString m_current;
    QStringList m_back;
    QStringList m_forward;
    QStringList m_recent;
    int m_maxHistory = 100;
    static constexpr int kMaxRecent = 20;
};

} // namespace fm
