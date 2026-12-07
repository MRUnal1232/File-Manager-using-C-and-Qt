#pragma once

#include <QMainWindow>

namespace fm {
class FileOpsService;
class NavigationController;
}
class OperationQueueWidget;
class PathBar;
class QAbstractItemView;
class QAction;
class QActionGroup;
class QDockWidget;
class QFileSystemModel;
class QLabel;
class QLineEdit;
class QListView;
class QMenu;
class QModelIndex;
class QStackedWidget;
class QTreeView;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(const QString &startPath = {}, QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    enum class ViewMode { Details, List, Icons };

    void createModels();
    void createViews();
    void createActions();
    void createMenusAndToolbar();
    void restoreSettings();

    void onPathChanged(const QString &path);
    void activateIndex(const QModelIndex &index);
    void setViewMode(ViewMode mode);
    void showContextMenu(const QPoint &pos);
    void updateActions();
    void updateStatus();
    void applyFilter(const QString &text);

    void copySelection(bool cut);
    void paste();
    void renameSelection();
    void trashSelection();
    void deleteSelectionPermanently();
    void newFolder();
    void newFile();
    void showProperties();
    void openSelection();
    void undo();

    QAbstractItemView *currentView() const;
    QStringList selectedPaths() const;
    void selectPath(const QString &path, int attempt = 0);
    void handleDrop(QAbstractItemView *view, class QDropEvent *event);

    fm::NavigationController *m_nav = nullptr;
    fm::FileOpsService *m_ops = nullptr;

    QFileSystemModel *m_dirModel = nullptr;  // folder tree
    QFileSystemModel *m_fileModel = nullptr; // folder contents

    QTreeView *m_tree = nullptr;
    QTreeView *m_detailsView = nullptr;
    QListView *m_listView = nullptr;
    QStackedWidget *m_viewStack = nullptr;
    PathBar *m_pathBar = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QDockWidget *m_queueDock = nullptr;
    OperationQueueWidget *m_queueWidget = nullptr;
    QLabel *m_statusItems = nullptr;
    QLabel *m_statusSpace = nullptr;
    QMenu *m_recentMenu = nullptr;
    ViewMode m_viewMode = ViewMode::Details;

    QAction *m_backAct = nullptr;
    QAction *m_forwardAct = nullptr;
    QAction *m_upAct = nullptr;
    QAction *m_homeAct = nullptr;
    QAction *m_openAct = nullptr;
    QAction *m_copyAct = nullptr;
    QAction *m_cutAct = nullptr;
    QAction *m_pasteAct = nullptr;
    QAction *m_renameAct = nullptr;
    QAction *m_trashAct = nullptr;
    QAction *m_deleteAct = nullptr;
    QAction *m_newFolderAct = nullptr;
    QAction *m_newFileAct = nullptr;
    QAction *m_propertiesAct = nullptr;
    QAction *m_undoAct = nullptr;
    QAction *m_showHiddenAct = nullptr;
    QAction *m_detailsAct = nullptr;
    QAction *m_listAct = nullptr;
    QAction *m_iconsAct = nullptr;
    QAction *m_editPathAct = nullptr;
    QAction *m_filterAct = nullptr;
};
