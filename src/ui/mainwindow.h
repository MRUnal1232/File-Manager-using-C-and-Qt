#pragma once

#include "filepane.h"

#include <QMainWindow>

namespace fm {
class BookmarkStore;
class FileOpsService;
namespace search { class SearchService; }
namespace organizer { class OrganizerService; }
}
class OperationQueueWidget;
class PathBar;
class PlacesPanel;
class PreviewPane;
class SearchPanel;
class QAction;
class QActionGroup;
class QDockWidget;
class QFileSystemModel;
class QLabel;
class QLineEdit;
class QMenu;
class QSplitter;
class QTabWidget;
class QTreeView;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(const QString &startPath = {}, QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    enum Side { Left = 0, Right = 1 };

    void createSidebar();
    void createPanes();
    void createActions();
    void createMenusAndToolbar();
    void restoreSession(const QString &startPath);
    void saveSession();

    // Tabs and panes
    FilePane *addTab(Side side, const QString &path, bool makeCurrent = true);
    void closeTab(Side side, int index);
    void cycleTab(int delta);
    void setSplit(bool on);
    void setActivePane(FilePane *pane);
    FilePane *activePane() const { return m_active; }
    FilePane *paneAt(Side side, int index) const;
    Side sideOf(FilePane *pane) const;
    void updateTabTitle(FilePane *pane);

    // Reactions to the active pane
    void syncToActivePane();
    void updateActions();
    void updateStatus();
    void updatePreview();
    void showContextMenu(const QPoint &globalPos);

    // Commands
    void copySelection(bool cut);
    void paste();
    void renameSelection();
    void trashSelection();
    void deleteSelectionPermanently();
    void newFolder();
    void newFile();
    void showProperties();
    void openSelection();
    void openSelectionInNewTab();
    void copyOrMoveToOtherPane(bool move);
    void toggleBookmark();
    void setViewMode(FilePane::ViewMode mode);
    void transfer(const QStringList &sources, const QString &dest, bool move);
    void openPath(const QString &path);   // folder: browse; file: open
    void revealPath(const QString &path); // show item selected in its folder
    void showSearch();
    void showDuplicates();
    void showDiskUsage();
    void showBatchRename();
    void showOrganizer();

    fm::FileOpsService *m_ops = nullptr;
    fm::BookmarkStore *m_bookmarks = nullptr;
    fm::search::SearchService *m_search = nullptr;
    fm::organizer::OrganizerService *m_organizer = nullptr;
    SearchPanel *m_searchPanel = nullptr;
    QDockWidget *m_searchDock = nullptr;

    QFileSystemModel *m_dirModel = nullptr;
    QTreeView *m_tree = nullptr;
    PlacesPanel *m_places = nullptr;

    QSplitter *m_paneSplitter = nullptr;
    QTabWidget *m_tabs[2] = {nullptr, nullptr};
    FilePane *m_active = nullptr;
    bool m_split = false;

    PathBar *m_pathBar = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QDockWidget *m_queueDock = nullptr;
    QDockWidget *m_previewDock = nullptr;
    PreviewPane *m_preview = nullptr;
    OperationQueueWidget *m_queueWidget = nullptr;
    QLabel *m_statusItems = nullptr;
    QLabel *m_statusSpace = nullptr;
    QMenu *m_recentMenu = nullptr;
    QMenu *m_bookmarksMenu = nullptr;

    QAction *m_backAct = nullptr;
    QAction *m_forwardAct = nullptr;
    QAction *m_upAct = nullptr;
    QAction *m_homeAct = nullptr;
    QAction *m_openAct = nullptr;
    QAction *m_openNewTabAct = nullptr;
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
    QAction *m_newTabAct = nullptr;
    QAction *m_closeTabAct = nullptr;
    QAction *m_nextTabAct = nullptr;
    QAction *m_prevTabAct = nullptr;
    QAction *m_splitAct = nullptr;
    QAction *m_switchPaneAct = nullptr;
    QAction *m_copyToOtherAct = nullptr;
    QAction *m_moveToOtherAct = nullptr;
    QAction *m_bookmarkAct = nullptr;
    QAction *m_themeActs[3] = {nullptr, nullptr, nullptr};
    QAction *m_searchAct = nullptr;
    QAction *m_duplicatesAct = nullptr;
    QAction *m_diskUsageAct = nullptr;
    QAction *m_batchRenameAct = nullptr;
    QAction *m_organizerAct = nullptr;
};
