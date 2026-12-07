#pragma once

#include <QWidget>

namespace fm {
class FileOpsService;
class NavigationController;
}
class QAbstractItemView;
class QDropEvent;
class QFileSystemModel;
class QFrame;
class QListView;
class QModelIndex;
class QStackedWidget;
class QTreeView;

// One browsing location: the contents view of a single tab. Each pane has
// its own navigation history, model, view mode and filter, so tabs and the
// two sides of the split view are independent.
class FilePane : public QWidget
{
    Q_OBJECT
public:
    enum class ViewMode { Details, List, Icons };

    explicit FilePane(fm::FileOpsService *ops, QWidget *parent = nullptr);

    fm::NavigationController *navigation() const { return m_nav; }
    QFileSystemModel *model() const { return m_model; }
    QString currentPath() const;
    QStringList selectedPaths() const;
    QAbstractItemView *currentView() const;
    int itemCount() const;

    ViewMode viewMode() const { return m_viewMode; }
    void setViewMode(ViewMode mode);
    void setShowHidden(bool show);
    void setNameFilter(const QString &text);
    QString nameFilter() const { return m_filter; }

    void selectPath(const QString &path, int attempt = 0);
    void focusView();
    void setActiveIndicator(bool visible);
    void setTabSwitchesPane(bool on) { m_tabSwitchesPane = on; }

signals:
    void pathChanged(const QString &path);
    void selectionChanged();
    void contentsChanged();
    void activated(FilePane *pane); // user interacted: make this the active pane
    void contextMenuRequested(const QPoint &globalPos);
    void openInNewTabRequested(const QString &path);
    void switchPaneRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void onPathChanged(const QString &path);
    void activateIndex(const QModelIndex &index);
    void handleDrop(QDropEvent *event);

    fm::FileOpsService *m_ops;
    fm::NavigationController *m_nav;
    QFileSystemModel *m_model;
    QTreeView *m_detailsView;
    QListView *m_listView;
    QStackedWidget *m_stack;
    QFrame *m_indicator;
    ViewMode m_viewMode = ViewMode::Details;
    QString m_filter;
    bool m_tabSwitchesPane = false;
};
