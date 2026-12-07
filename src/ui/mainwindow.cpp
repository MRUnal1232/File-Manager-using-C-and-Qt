#include "mainwindow.h"

#include <algorithm>


#include "batchrenamedialog.h"
#include "bookmarkstore.h"
#include "conflictprompt.h"
#include "diskusagedialog.h"
#include "duplicatesdialog.h"
#include "search/searchservice.h"
#include "searchpanel.h"
#include "navigationcontroller.h"
#include "organizer/organizerservice.h"
#include "organizerdialog.h"
#include "operationqueuewidget.h"
#include "pathbar.h"
#include "placespanel.h"
#include "previewpane.h"
#include "propertiesdialog.h"
#include "services/fileopsservice.h"
#include "thememanager.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QStorageInfo>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>

using namespace fm;

namespace {
const char kCutMime[] = "application/x-qfm-cut";

QString folderTitle(const QString &path)
{
    const QString name = QDir(path).dirName();
    return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
}
} // namespace

MainWindow::MainWindow(const QString &startPath, QWidget *parent)
    : QMainWindow(parent)
    , m_ops(new FileOpsService(this))
    , m_bookmarks(new BookmarkStore(this))
    , m_search(new search::SearchService(search::SearchService::defaultDatabasePath(), this))
    , m_organizer(new organizer::OrganizerService(m_ops, organizer::OrganizerService::defaultRulesPath(), this))
{
    setWindowTitle(tr("File Manager"));
    resize(1280, 760);
    {
        QSettings s;
        m_bookmarks->load(s);
        ThemeManager::apply(ThemeManager::fromString(s.value(QStringLiteral("view/theme")).toString()));
    }

    createSidebar();
    createPanes();
    createActions();
    createMenusAndToolbar();

    connect(m_ops, &FileOpsService::undoAvailableChanged, this, &MainWindow::updateActions);
    connect(m_ops, &FileOpsService::operationFinished, this, [this](const OperationInfo &info) {
        updateStatus();
        // Keep the search index in step with what we just changed.
        if (!info.destination.isEmpty())
            m_search->refreshDirectory(info.destination);
        for (const QString &src : info.sources)
            m_search->refreshDirectory(QFileInfo(src).absolutePath());
        if (info.state == OperationState::CompletedWithErrors || info.state == OperationState::Failed) {
            m_queueDock->show();
            statusBar()->showMessage(tr("%1: %n error(s)", nullptr, int(info.errors.size()))
                                         .arg(info.description()), 8000);
        }
    });
    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, &MainWindow::updateActions);
    connect(m_organizer, &organizer::OrganizerService::runFinished, this, [this](int n, bool automatic) {
        if (n > 0 || !automatic)
            statusBar()->showMessage(tr("Auto-organiser: %n file(s) queued", nullptr, n), 6000);
    });

    restoreSession(startPath);
}

MainWindow::~MainWindow() = default;

// ---------------------------------------------------------------- setup ----

void MainWindow::createSidebar()
{
    m_places = new PlacesPanel(m_bookmarks);
    connect(m_places, &PlacesPanel::navigateRequested, this, [this](const QString &p) {
        if (m_active && !m_active->navigation()->navigateTo(p))
            statusBar()->showMessage(tr("\"%1\" is not available").arg(QDir::toNativeSeparators(p)), 4000);
    });
    connect(m_places, &PlacesPanel::openInNewTabRequested, this, [this](const QString &p) {
        addTab(sideOf(m_active), p);
    });

    m_dirModel = new QFileSystemModel(this);
    m_dirModel->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Drives);
    m_dirModel->setReadOnly(true);
    m_dirModel->setRootPath(QString());

    m_tree = new QTreeView;
    m_tree->setModel(m_dirModel);
    m_tree->setHeaderHidden(true);
    for (int c = 1; c < m_dirModel->columnCount(); ++c)
        m_tree->hideColumn(c);
    connect(m_tree, &QTreeView::clicked, this, [this](const QModelIndex &idx) {
        if (m_active)
            m_active->navigation()->navigateTo(m_dirModel->filePath(idx));
    });
}

void MainWindow::createPanes()
{
    m_paneSplitter = new QSplitter(Qt::Horizontal);
    m_paneSplitter->setChildrenCollapsible(false);
    for (Side side : {Left, Right}) {
        auto *tabs = new QTabWidget;
        tabs->setDocumentMode(true);
        tabs->setTabsClosable(true);
        tabs->setMovable(true);
        tabs->setUsesScrollButtons(true);
        auto *plus = new QToolButton(tabs);
        plus->setText(QStringLiteral("+"));
        plus->setAutoRaise(true);
        plus->setToolTip(tr("New Tab (Ctrl+T)"));
        tabs->setCornerWidget(plus, Qt::TopRightCorner);
        connect(plus, &QToolButton::clicked, this, [this, side] {
            const FilePane *current = paneAt(side, m_tabs[side]->currentIndex());
            addTab(side, current ? current->currentPath() : QDir::homePath());
        });
        connect(tabs, &QTabWidget::tabCloseRequested, this, [this, side](int i) { closeTab(side, i); });
        connect(tabs->tabBar(), &QTabBar::tabBarDoubleClicked, this, [this, side](int i) {
            if (i < 0)
                addTab(side, m_active ? m_active->currentPath() : QDir::homePath());
        });
        connect(tabs, &QTabWidget::currentChanged, this, [this, side](int i) {
            if (FilePane *pane = paneAt(side, i))
                setActivePane(pane);
        });
        m_tabs[side] = tabs;
        m_paneSplitter->addWidget(tabs);
    }
    m_tabs[Right]->hide();

    auto *sidebar = new QSplitter(Qt::Vertical);
    sidebar->addWidget(m_places);
    sidebar->addWidget(m_tree);
    sidebar->setStretchFactor(1, 1);
    sidebar->setSizes({280, 420});

    auto *main = new QSplitter(Qt::Horizontal);
    main->setObjectName(QStringLiteral("mainSplitter"));
    main->addWidget(sidebar);
    main->addWidget(m_paneSplitter);
    main->setStretchFactor(1, 1);
    main->setSizes({240, 1040});
    setCentralWidget(main);

    m_queueWidget = new OperationQueueWidget(m_ops, this);
    m_queueDock = new QDockWidget(tr("Operations"), this);
    m_queueDock->setObjectName(QStringLiteral("operationsDock"));
    m_queueDock->setWidget(m_queueWidget);
    addDockWidget(Qt::BottomDockWidgetArea, m_queueDock);
    m_queueDock->hide();
    connect(m_ops, &FileOpsService::operationAdded, m_queueDock, &QWidget::show);

    m_preview = new PreviewPane(this);
    m_previewDock = new QDockWidget(tr("Preview"), this);
    m_previewDock->setObjectName(QStringLiteral("previewDock"));
    m_previewDock->setWidget(m_preview);
    addDockWidget(Qt::RightDockWidgetArea, m_previewDock);
    resizeDocks({m_previewDock}, {300}, Qt::Horizontal);

    m_searchPanel = new SearchPanel(m_search, this);
    m_searchDock = new QDockWidget(tr("Search"), this);
    m_searchDock->setObjectName(QStringLiteral("searchDock"));
    m_searchDock->setWidget(m_searchPanel);
    addDockWidget(Qt::BottomDockWidgetArea, m_searchDock);
    tabifyDockWidget(m_queueDock, m_searchDock);
    m_searchDock->hide();
    connect(m_searchPanel, &SearchPanel::openRequested, this, &MainWindow::openPath);
    connect(m_searchPanel, &SearchPanel::revealRequested, this, &MainWindow::revealPath);

    m_statusItems = new QLabel;
    m_statusSpace = new QLabel;
    statusBar()->addWidget(m_statusItems, 1);
    statusBar()->addPermanentWidget(m_statusSpace);
}

void MainWindow::createActions()
{
    auto make = [this](const QString &text, QStyle::StandardPixmap icon, const QKeySequence &key,
                       void (MainWindow::*slot)()) {
        auto *a = new QAction(text, this);
        if (icon != QStyle::SP_CustomBase)
            a->setIcon(style()->standardIcon(icon));
        if (!key.isEmpty())
            a->setShortcut(key);
        if (slot)
            connect(a, &QAction::triggered, this, slot);
        return a;
    };
    const auto none = QStyle::SP_CustomBase;

    m_backAct = make(tr("Back"), QStyle::SP_ArrowBack, {}, nullptr);
    m_backAct->setShortcuts(QKeySequence::Back);
    connect(m_backAct, &QAction::triggered, this, [this] { m_active->navigation()->back(); });
    m_forwardAct = make(tr("Forward"), QStyle::SP_ArrowForward, {}, nullptr);
    m_forwardAct->setShortcuts(QKeySequence::Forward);
    connect(m_forwardAct, &QAction::triggered, this, [this] { m_active->navigation()->forward(); });
    m_upAct = make(tr("Up"), QStyle::SP_ArrowUp, QKeySequence(Qt::ALT | Qt::Key_Up), nullptr);
    connect(m_upAct, &QAction::triggered, this, [this] { m_active->navigation()->up(); });
    m_homeAct = make(tr("Home"), QStyle::SP_DirHomeIcon, QKeySequence(Qt::ALT | Qt::Key_Home), nullptr);
    connect(m_homeAct, &QAction::triggered, this, [this] { m_active->navigation()->home(); });

    m_openAct = make(tr("Open"), none, {}, &MainWindow::openSelection);
    m_openNewTabAct = make(tr("Open in New Tab"), none, {}, &MainWindow::openSelectionInNewTab);
    m_copyAct = make(tr("Copy"), none, QKeySequence::Copy, nullptr);
    connect(m_copyAct, &QAction::triggered, this, [this] { copySelection(false); });
    m_cutAct = make(tr("Cut"), none, QKeySequence::Cut, nullptr);
    connect(m_cutAct, &QAction::triggered, this, [this] { copySelection(true); });
    m_pasteAct = make(tr("Paste"), none, QKeySequence::Paste, &MainWindow::paste);
    m_renameAct = make(tr("Rename…"), none, QKeySequence(Qt::Key_F2), &MainWindow::renameSelection);
    m_trashAct = make(tr("Move to Trash"), QStyle::SP_TrashIcon, QKeySequence::Delete, &MainWindow::trashSelection);
    m_deleteAct = make(tr("Delete Permanently…"), none, QKeySequence(Qt::SHIFT | Qt::Key_Delete),
                       &MainWindow::deleteSelectionPermanently);
    m_newFolderAct = make(tr("New Folder"), QStyle::SP_FileDialogNewFolder,
                          QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N), &MainWindow::newFolder);
    m_newFileAct = make(tr("New File"), QStyle::SP_FileIcon, {}, &MainWindow::newFile);
    m_propertiesAct = make(tr("Properties"), QStyle::SP_FileDialogInfoView,
                           QKeySequence(Qt::ALT | Qt::Key_Return), &MainWindow::showProperties);
    m_undoAct = make(tr("Undo"), none, QKeySequence::Undo, nullptr);
    connect(m_undoAct, &QAction::triggered, this, [this] {
        if (m_ops->canUndo())
            m_ops->undo();
    });
    m_copyToOtherAct = make(tr("Copy to Other Pane"), none, QKeySequence(Qt::Key_F5), nullptr);
    connect(m_copyToOtherAct, &QAction::triggered, this, [this] { copyOrMoveToOtherPane(false); });
    m_moveToOtherAct = make(tr("Move to Other Pane"), none, QKeySequence(Qt::Key_F6), nullptr);
    connect(m_moveToOtherAct, &QAction::triggered, this, [this] { copyOrMoveToOtherPane(true); });

    // File actions only fire while a file view has focus, so Ctrl+C or
    // Delete in the path bar / filter box keep their text-editing meaning.
    for (QAction *a : {m_openAct, m_copyAct, m_cutAct, m_pasteAct, m_renameAct, m_trashAct, m_deleteAct,
                       m_propertiesAct, m_copyToOtherAct, m_moveToOtherAct}) {
        a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        m_paneSplitter->addAction(a);
    }

    m_newTabAct = make(tr("New Tab"), none, QKeySequence::AddTab, nullptr);
    connect(m_newTabAct, &QAction::triggered, this, [this] {
        addTab(sideOf(m_active), m_active ? m_active->currentPath() : QDir::homePath());
    });
    m_closeTabAct = make(tr("Close Tab"), none, QKeySequence::Close, nullptr);
    connect(m_closeTabAct, &QAction::triggered, this, [this] {
        const Side side = sideOf(m_active);
        closeTab(side, m_tabs[side]->indexOf(m_active));
    });
    m_nextTabAct = make(tr("Next Tab"), none, {}, nullptr);
    m_nextTabAct->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Tab), QKeySequence(Qt::CTRL | Qt::Key_PageDown)});
    connect(m_nextTabAct, &QAction::triggered, this, [this] { cycleTab(1); });
    m_prevTabAct = make(tr("Previous Tab"), none, {}, nullptr);
    m_prevTabAct->setShortcuts({QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab),
                                QKeySequence(Qt::CTRL | Qt::Key_PageUp)});
    connect(m_prevTabAct, &QAction::triggered, this, [this] { cycleTab(-1); });

    m_splitAct = make(tr("Split View"), none, QKeySequence(Qt::Key_F3), nullptr);
    m_splitAct->setCheckable(true);
    connect(m_splitAct, &QAction::toggled, this, &MainWindow::setSplit);
    m_switchPaneAct = make(tr("Switch Pane\tTab"), none, {}, nullptr);
    connect(m_switchPaneAct, &QAction::triggered, this, [this] {
        if (!m_split)
            return;
        const Side other = sideOf(m_active) == Left ? Right : Left;
        if (FilePane *p = paneAt(other, m_tabs[other]->currentIndex())) {
            setActivePane(p);
            p->focusView();
        }
    });

    m_searchAct = make(tr("Search Everywhere…"), QStyle::SP_FileDialogContentsView,
                       QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), &MainWindow::showSearch);
    m_duplicatesAct = make(tr("Find Duplicate Files…"), none, {}, &MainWindow::showDuplicates);
    m_diskUsageAct = make(tr("Disk Usage…"), QStyle::SP_DriveHDIcon, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_U),
                          &MainWindow::showDiskUsage);

    m_batchRenameAct = make(tr("Batch Rename…"), none, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R),
                            &MainWindow::showBatchRename);
    m_organizerAct = make(tr("Auto-Organiser…"), none, {}, &MainWindow::showOrganizer);

    m_bookmarkAct = make(tr("Bookmark This Folder"), none, QKeySequence(Qt::CTRL | Qt::Key_D),
                         &MainWindow::toggleBookmark);

    m_showHiddenAct = new QAction(tr("Show Hidden Files"), this);
    m_showHiddenAct->setCheckable(true);
    m_showHiddenAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));
    connect(m_showHiddenAct, &QAction::toggled, this, [this](bool on) {
        for (Side side : {Left, Right})
            for (int i = 0; i < m_tabs[side]->count(); ++i)
                paneAt(side, i)->setShowHidden(on);
        const QDir::Filters d = QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Drives;
        m_dirModel->setFilter(on ? d | QDir::Hidden : d);
    });

    auto *modeGroup = new QActionGroup(this);
    m_detailsAct = new QAction(style()->standardIcon(QStyle::SP_FileDialogDetailedView), tr("Details"), modeGroup);
    m_detailsAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_1));
    m_listAct = new QAction(style()->standardIcon(QStyle::SP_FileDialogListView), tr("List"), modeGroup);
    m_listAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_2));
    m_iconsAct = new QAction(tr("Icons"), modeGroup);
    m_iconsAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_3));
    for (QAction *a : modeGroup->actions())
        a->setCheckable(true);
    m_detailsAct->setChecked(true);
    connect(m_detailsAct, &QAction::triggered, this, [this] { setViewMode(FilePane::ViewMode::Details); });
    connect(m_listAct, &QAction::triggered, this, [this] { setViewMode(FilePane::ViewMode::List); });
    connect(m_iconsAct, &QAction::triggered, this, [this] { setViewMode(FilePane::ViewMode::Icons); });

    auto *themeGroup = new QActionGroup(this);
    const QString themeNames[3] = {tr("System"), tr("Light"), tr("Dark")};
    const QString current = QSettings().value(QStringLiteral("view/theme"), QStringLiteral("system")).toString();
    for (int i = 0; i < 3; ++i) {
        const auto theme = static_cast<ThemeManager::Theme>(i);
        m_themeActs[i] = new QAction(themeNames[i], themeGroup);
        m_themeActs[i]->setCheckable(true);
        m_themeActs[i]->setChecked(ThemeManager::toString(theme) == current);
        connect(m_themeActs[i], &QAction::triggered, this, [theme] {
            ThemeManager::apply(theme);
            QSettings().setValue(QStringLiteral("view/theme"), ThemeManager::toString(theme));
        });
    }

    m_editPathAct = new QAction(tr("Edit Location"), this);
    m_editPathAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    m_filterAct = new QAction(tr("Filter"), this);
    m_filterAct->setShortcut(QKeySequence::Find);
}

void MainWindow::createMenusAndToolbar()
{
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(m_newTabAct);
    fileMenu->addAction(m_closeTabAct);
    fileMenu->addSeparator();
    fileMenu->addAction(m_newFolderAct);
    fileMenu->addAction(m_newFileAct);
    fileMenu->addSeparator();
    fileMenu->addAction(m_openAct);
    fileMenu->addAction(m_openNewTabAct);
    fileMenu->addAction(m_propertiesAct);
    fileMenu->addSeparator();
    QAction *quit = fileMenu->addAction(tr("Quit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);

    QMenu *editMenu = menuBar()->addMenu(tr("&Edit"));
    editMenu->addAction(m_undoAct);
    editMenu->addSeparator();
    editMenu->addAction(m_cutAct);
    editMenu->addAction(m_copyAct);
    editMenu->addAction(m_pasteAct);
    editMenu->addSeparator();
    editMenu->addAction(m_copyToOtherAct);
    editMenu->addAction(m_moveToOtherAct);
    editMenu->addSeparator();
    editMenu->addAction(m_renameAct);
    editMenu->addAction(m_batchRenameAct);
    editMenu->addAction(m_trashAct);
    editMenu->addAction(m_deleteAct);
    editMenu->addSeparator();
    editMenu->addAction(tr("Select All"), this, [this] { m_active->currentView()->selectAll(); });

    QMenu *viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(m_detailsAct);
    viewMenu->addAction(m_listAct);
    viewMenu->addAction(m_iconsAct);
    viewMenu->addSeparator();
    viewMenu->addAction(m_splitAct);
    viewMenu->addAction(m_switchPaneAct);
    viewMenu->addAction(m_nextTabAct);
    viewMenu->addAction(m_prevTabAct);
    viewMenu->addSeparator();
    viewMenu->addAction(m_showHiddenAct);
    QAction *previewToggle = m_previewDock->toggleViewAction();
    previewToggle->setShortcut(QKeySequence(Qt::ALT | Qt::Key_P));
    viewMenu->addAction(previewToggle);
    viewMenu->addAction(m_queueDock->toggleViewAction());
    QMenu *themeMenu = viewMenu->addMenu(tr("Theme"));
    for (QAction *a : m_themeActs)
        themeMenu->addAction(a);

    QMenu *goMenu = menuBar()->addMenu(tr("&Go"));
    goMenu->addAction(m_backAct);
    goMenu->addAction(m_forwardAct);
    goMenu->addAction(m_upAct);
    goMenu->addAction(m_homeAct);
    goMenu->addAction(m_editPathAct);
    m_recentMenu = goMenu->addMenu(tr("Recent Locations"));
    connect(m_recentMenu, &QMenu::aboutToShow, this, [this] {
        m_recentMenu->clear();
        for (const QString &p : m_active->navigation()->recentLocations())
            m_recentMenu->addAction(QDir::toNativeSeparators(p), this,
                                    [this, p] { m_active->navigation()->navigateTo(p); });
    });

    m_bookmarksMenu = menuBar()->addMenu(tr("&Bookmarks"));
    m_bookmarksMenu->addAction(m_bookmarkAct); // keeps the shortcut alive while the menu is closed
    connect(m_bookmarksMenu, &QMenu::aboutToShow, this, [this] {
        m_bookmarksMenu->clear();
        m_bookmarksMenu->addAction(m_bookmarkAct);
        m_bookmarksMenu->addSeparator();
        for (const Bookmark &b : m_bookmarks->bookmarks()) {
            QAction *a = m_bookmarksMenu->addAction(style()->standardIcon(QStyle::SP_DirLinkIcon), b.name, this,
                                                    [this, p = b.path] { m_active->navigation()->navigateTo(p); });
            a->setToolTip(QDir::toNativeSeparators(b.path));
            a->setEnabled(QFileInfo(b.path).isDir());
        }
        if (m_bookmarks->bookmarks().isEmpty())
            m_bookmarksMenu->addAction(tr("No bookmarks yet"))->setEnabled(false);
    });

    QMenu *toolsMenu = menuBar()->addMenu(tr("&Tools"));
    toolsMenu->addAction(m_searchAct);
    toolsMenu->addAction(m_duplicatesAct);
    toolsMenu->addAction(m_diskUsageAct);
    toolsMenu->addSeparator();
    toolsMenu->addAction(m_batchRenameAct);
    toolsMenu->addAction(m_organizerAct);
    toolsMenu->addSeparator();
    toolsMenu->addAction(tr("Index This Folder for Search"), this, [this] {
        m_search->addRoot(m_active->currentPath());
        m_searchDock->show();
        m_searchDock->raise();
    });
    viewMenu->addAction(m_searchDock->toggleViewAction());

    QToolBar *tb = addToolBar(tr("Navigation"));
    tb->setObjectName(QStringLiteral("navigationToolbar"));
    tb->setMovable(false);
    tb->addAction(m_backAct);
    tb->addAction(m_forwardAct);
    tb->addAction(m_upAct);
    tb->addAction(m_homeAct);

    m_pathBar = new PathBar(tb);
    m_pathBar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    tb->addWidget(m_pathBar);
    connect(m_pathBar, &PathBar::pathRequested, this, [this](const QString &p) {
        if (!m_active->navigation()->navigateTo(p))
            QMessageBox::warning(this, tr("Location not found"),
                                 tr("\"%1\" is not a folder.").arg(QDir::toNativeSeparators(p)));
    });
    connect(m_editPathAct, &QAction::triggered, m_pathBar, &PathBar::startEditing);

    m_filterEdit = new QLineEdit(tb);
    m_filterEdit->setPlaceholderText(tr("Filter this folder"));
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->setMaximumWidth(220);
    tb->addWidget(m_filterEdit);
    connect(m_filterEdit, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (m_active)
            m_active->setNameFilter(text);
    });
    connect(m_filterAct, &QAction::triggered, m_filterEdit, [this] {
        m_filterEdit->setFocus();
        m_filterEdit->selectAll();
    });
    addAction(m_filterAct);
    addAction(m_editPathAct);

    tb->addSeparator();
    tb->addAction(m_newFolderAct);
    tb->addAction(m_trashAct);
    tb->addSeparator();
    tb->addAction(m_detailsAct);
    tb->addAction(m_listAct);
    tb->addSeparator();
    tb->addAction(m_splitAct);
    tb->addAction(m_searchAct);
    tb->addAction(m_diskUsageAct);
}

// ------------------------------------------------------------- session ----

void MainWindow::restoreSession(const QString &startPath)
{
    QSettings s;
    restoreGeometry(s.value(QStringLiteral("window/geometry")).toByteArray());
    restoreState(s.value(QStringLiteral("window/state")).toByteArray());
    m_showHiddenAct->setChecked(s.value(QStringLiteral("view/showHidden"), false).toBool());

    if (!startPath.isEmpty()) {
        addTab(Left, QFileInfo(startPath).isDir() ? startPath : QDir::homePath());
        return;
    }
    for (Side side : {Left, Right}) {
        const QString key = side == Left ? QStringLiteral("left") : QStringLiteral("right");
        const QStringList paths = s.value(QStringLiteral("session/%1/tabs").arg(key)).toStringList();
        const QList<QVariant> modes = s.value(QStringLiteral("session/%1/modes").arg(key)).toList();
        for (int i = 0; i < paths.size(); ++i) {
            if (!QFileInfo(paths.at(i)).isDir())
                continue;
            FilePane *pane = addTab(side, paths.at(i), false);
            pane->setViewMode(static_cast<FilePane::ViewMode>(qBound(0, modes.value(i).toInt(), 2)));
        }
        const int current = s.value(QStringLiteral("session/%1/current").arg(key)).toInt();
        if (current >= 0 && current < m_tabs[side]->count())
            m_tabs[side]->setCurrentIndex(current);
    }
    if (m_tabs[Left]->count() == 0)
        addTab(Left, QDir::homePath());
    const bool split = s.value(QStringLiteral("session/split"), false).toBool() && m_tabs[Right]->count() > 0;
    m_splitAct->setChecked(split);
    setActivePane(paneAt(Left, m_tabs[Left]->currentIndex()));
}

void MainWindow::saveSession()
{
    QSettings s;
    s.setValue(QStringLiteral("window/geometry"), saveGeometry());
    s.setValue(QStringLiteral("window/state"), saveState());
    s.setValue(QStringLiteral("view/showHidden"), m_showHiddenAct->isChecked());
    for (Side side : {Left, Right}) {
        const QString key = side == Left ? QStringLiteral("left") : QStringLiteral("right");
        QStringList paths;
        QList<QVariant> modes;
        for (int i = 0; i < m_tabs[side]->count(); ++i) {
            paths << paneAt(side, i)->currentPath();
            modes << static_cast<int>(paneAt(side, i)->viewMode());
        }
        s.setValue(QStringLiteral("session/%1/tabs").arg(key), paths);
        s.setValue(QStringLiteral("session/%1/modes").arg(key), modes);
        s.setValue(QStringLiteral("session/%1/current").arg(key), m_tabs[side]->currentIndex());
    }
    s.setValue(QStringLiteral("session/split"), m_split);
    m_bookmarks->save(s);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!m_ops->isIdle()) {
        const auto answer = QMessageBox::question(
            this, tr("Operations in progress"),
            tr("File operations are still running. Cancel them and quit?"));
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        m_ops->cancelAll();
    }
    saveSession();
    event->accept();
}

// ------------------------------------------------------- tabs & panes ----

FilePane *MainWindow::paneAt(Side side, int index) const
{
    return qobject_cast<FilePane *>(m_tabs[side]->widget(index));
}

MainWindow::Side MainWindow::sideOf(FilePane *pane) const
{
    return pane && m_tabs[Right]->indexOf(pane) >= 0 ? Right : Left;
}

FilePane *MainWindow::addTab(Side side, const QString &path, bool makeCurrent)
{
    auto *pane = new FilePane(m_ops);
    pane->setShowHidden(m_showHiddenAct->isChecked());
    pane->setTabSwitchesPane(m_split);
    pane->setViewMode(m_active ? m_active->viewMode() : FilePane::ViewMode::Details);

    connect(pane, &FilePane::pathChanged, this, [this, pane] {
        updateTabTitle(pane);
        if (pane == m_active)
            syncToActivePane();
    });
    connect(pane, &FilePane::selectionChanged, this, [this, pane] {
        if (pane == m_active) {
            updateActions();
            updateStatus();
            updatePreview();
        }
    });
    connect(pane, &FilePane::contentsChanged, this, [this, pane] {
        if (pane == m_active)
            updateStatus();
    });
    connect(pane->navigation(), &NavigationController::historyChanged, this, [this, pane] {
        if (pane == m_active)
            updateActions();
    });
    connect(pane, &FilePane::activated, this, &MainWindow::setActivePane);
    connect(pane, &FilePane::contextMenuRequested, this, &MainWindow::showContextMenu);
    connect(pane, &FilePane::openInNewTabRequested, this, [this, pane](const QString &p) {
        addTab(sideOf(pane), p, false);
    });
    connect(pane, &FilePane::switchPaneRequested, m_switchPaneAct, &QAction::trigger);

    if (!pane->navigation()->navigateTo(path))
        pane->navigation()->home();

    const QSignalBlocker block(m_tabs[side]); // activation is handled below
    const int index = m_tabs[side]->addTab(pane, folderTitle(pane->currentPath()));
    m_tabs[side]->setTabToolTip(index, QDir::toNativeSeparators(pane->currentPath()));
    if (makeCurrent) {
        m_tabs[side]->setCurrentIndex(index);
        setActivePane(pane);
        pane->focusView();
    }
    return pane;
}

void MainWindow::closeTab(Side side, int index)
{
    FilePane *pane = paneAt(side, index);
    if (!pane)
        return;
    if (m_tabs[side]->count() == 1) {
        if (side == Right)
            m_splitAct->setChecked(false); // closing the last right tab closes the split
        return; // the left side always keeps one tab
    }
    if (pane == m_active)
        m_active = nullptr;
    m_tabs[side]->removeTab(index);
    pane->deleteLater();
    if (!m_active)
        setActivePane(paneAt(side, m_tabs[side]->currentIndex()));
}

void MainWindow::cycleTab(int delta)
{
    const Side side = sideOf(m_active);
    const int n = m_tabs[side]->count();
    if (n > 1)
        m_tabs[side]->setCurrentIndex((m_tabs[side]->currentIndex() + delta + n) % n);
}

void MainWindow::setSplit(bool on)
{
    m_split = on;
    if (on && m_tabs[Right]->count() == 0) {
        const QSignalBlocker block(m_tabs[Right]);
        addTab(Right, m_active ? m_active->currentPath() : QDir::homePath(), false);
    }
    m_tabs[Right]->setVisible(on);
    if (on)
        m_paneSplitter->setSizes({1, 1});
    for (Side side : {Left, Right})
        for (int i = 0; i < m_tabs[side]->count(); ++i)
            paneAt(side, i)->setTabSwitchesPane(on);
    if (!on && sideOf(m_active) == Right)
        setActivePane(paneAt(Left, m_tabs[Left]->currentIndex()));
    else if (m_active)
        setActivePane(m_active);
    updateActions();
}

void MainWindow::setActivePane(FilePane *pane)
{
    if (!pane)
        return;
    if (m_active && m_active != pane)
        m_active->setActiveIndicator(false);
    m_active = pane;
    // In split view, a thin highlight line marks which side commands act on.
    for (Side side : {Left, Right})
        for (int i = 0; i < m_tabs[side]->count(); ++i)
            paneAt(side, i)->setActiveIndicator(m_split && paneAt(side, i) == pane);
    syncToActivePane();
}

void MainWindow::updateTabTitle(FilePane *pane)
{
    const Side side = sideOf(pane);
    const int index = m_tabs[side]->indexOf(pane);
    if (index < 0)
        return;
    m_tabs[side]->setTabText(index, folderTitle(pane->currentPath()));
    m_tabs[side]->setTabToolTip(index, QDir::toNativeSeparators(pane->currentPath()));
}

void MainWindow::syncToActivePane()
{
    if (!m_active)
        return;
    const QString path = m_active->currentPath();
    m_pathBar->setPath(path);
    m_places->setCurrentPath(path);
    m_searchPanel->setCurrentFolder(path);

    const QModelIndex treeIdx = m_dirModel->index(path);
    m_tree->setCurrentIndex(treeIdx);
    m_tree->expand(treeIdx);
    m_tree->scrollTo(treeIdx);

    {
        const QSignalBlocker block(m_filterEdit);
        m_filterEdit->setText(m_active->nameFilter());
    }
    switch (m_active->viewMode()) {
    case FilePane::ViewMode::Details: m_detailsAct->setChecked(true); break;
    case FilePane::ViewMode::List: m_listAct->setChecked(true); break;
    case FilePane::ViewMode::Icons: m_iconsAct->setChecked(true); break;
    }
    setWindowTitle(tr("%1 — File Manager").arg(folderTitle(path)));
    updateActions();
    updateStatus();
    updatePreview();
}

void MainWindow::setViewMode(FilePane::ViewMode mode)
{
    if (m_active)
        m_active->setViewMode(mode);
}

// ------------------------------------------------------- status & UI ----

void MainWindow::updateActions()
{
    if (!m_active || !m_undoAct)
        return;
    NavigationController *nav = m_active->navigation();
    m_backAct->setEnabled(nav->canGoBack());
    m_forwardAct->setEnabled(nav->canGoForward());
    m_upAct->setEnabled(nav->canGoUp());

    const QStringList sel = m_active->selectedPaths();
    const int n = int(sel.size());
    m_openAct->setEnabled(n > 0);
    m_openNewTabAct->setEnabled(n == 1 && QFileInfo(sel.first()).isDir());
    m_copyAct->setEnabled(n > 0);
    m_cutAct->setEnabled(n > 0);
    m_renameAct->setEnabled(n >= 1);
    m_batchRenameAct->setEnabled(n >= 1);
    m_trashAct->setEnabled(n > 0);
    m_deleteAct->setEnabled(n > 0);
    m_copyToOtherAct->setEnabled(m_split && n > 0);
    m_moveToOtherAct->setEnabled(m_split && n > 0);
    m_switchPaneAct->setEnabled(m_split);

    const QMimeData *mime = QApplication::clipboard()->mimeData();
    m_pasteAct->setEnabled(mime && mime->hasUrls());

    m_undoAct->setEnabled(m_ops->canUndo());
    m_undoAct->setText(m_ops->canUndo() ? tr("Undo %1").arg(m_ops->undoLabel()) : tr("Undo"));

    const bool bookmarked = m_bookmarks->contains(m_active->currentPath());
    m_bookmarkAct->setText(bookmarked ? tr("Remove Bookmark") : tr("Bookmark This Folder"));
    m_closeTabAct->setEnabled(m_tabs[sideOf(m_active)]->count() > 1 || sideOf(m_active) == Right);
}

void MainWindow::updateStatus()
{
    if (!m_active || !m_statusItems)
        return;
    const QStringList sel = m_active->selectedPaths();
    QString text = tr("%n item(s)", nullptr, m_active->itemCount());
    if (!sel.isEmpty()) {
        qint64 bytes = 0;
        for (const QString &p : sel) {
            const QFileInfo fi(p);
            if (!fi.isDir())
                bytes += fi.size();
        }
        text += tr(" · %n selected", nullptr, int(sel.size()));
        if (bytes > 0)
            text += QStringLiteral(" (%1)").arg(formatBytes(bytes));
    }
    m_statusItems->setText(text);

    const QStorageInfo storage(m_active->currentPath());
    if (storage.isValid())
        m_statusSpace->setText(tr("%1 free of %2")
                                   .arg(formatBytes(storage.bytesAvailable()), formatBytes(storage.bytesTotal())));
}

void MainWindow::updatePreview()
{
    if (m_active && m_preview)
        m_preview->showItems(m_active->selectedPaths(), m_active->currentPath());
}

void MainWindow::showContextMenu(const QPoint &globalPos)
{
    updateActions();
    QMenu menu(this);
    if (!m_active->selectedPaths().isEmpty()) {
        menu.addAction(m_openAct);
        if (m_openNewTabAct->isEnabled())
            menu.addAction(m_openNewTabAct);
        menu.addSeparator();
        menu.addAction(m_cutAct);
        menu.addAction(m_copyAct);
        menu.addAction(m_pasteAct);
        if (m_split) {
            menu.addAction(m_copyToOtherAct);
            menu.addAction(m_moveToOtherAct);
        }
        menu.addSeparator();
        menu.addAction(m_renameAct);
        if (m_active->selectedPaths().size() > 1)
            menu.addAction(m_batchRenameAct);
        menu.addAction(m_trashAct);
        menu.addAction(m_deleteAct);
    } else {
        menu.addAction(m_newFolderAct);
        menu.addAction(m_newFileAct);
        menu.addAction(m_pasteAct);
        menu.addAction(m_undoAct);
        menu.addSeparator();
        menu.addAction(m_bookmarkAct);
    }
    menu.addSeparator();
    menu.addAction(m_propertiesAct);
    menu.exec(globalPos);
}

// ------------------------------------------------------- file commands ----

void MainWindow::openSelection()
{
    const QStringList paths = m_active->selectedPaths();
    if (paths.size() == 1 && QFileInfo(paths.first()).isDir()) {
        m_active->navigation()->navigateTo(paths.first());
        return;
    }
    for (const QString &p : paths)
        if (!QFileInfo(p).isDir())
            QDesktopServices::openUrl(QUrl::fromLocalFile(p));
}

void MainWindow::openSelectionInNewTab()
{
    for (const QString &p : m_active->selectedPaths())
        if (QFileInfo(p).isDir())
            addTab(sideOf(m_active), p, false);
}

void MainWindow::copyOrMoveToOtherPane(bool move)
{
    if (!m_split)
        return;
    const Side other = sideOf(m_active) == Left ? Right : Left;
    FilePane *target = paneAt(other, m_tabs[other]->currentIndex());
    const QStringList paths = m_active->selectedPaths();
    if (!target || paths.isEmpty())
        return;
    transfer(paths, target->currentPath(), move);
}

void MainWindow::toggleBookmark()
{
    const QString path = m_active->currentPath();
    if (m_bookmarks->contains(path)) {
        m_bookmarks->remove(path);
        statusBar()->showMessage(tr("Bookmark removed"), 3000);
    } else if (m_bookmarks->add(path)) {
        statusBar()->showMessage(tr("Bookmarked \"%1\"").arg(folderTitle(path)), 3000);
    }
    QSettings s;
    m_bookmarks->save(s);
    updateActions();
}

void MainWindow::copySelection(bool cut)
{
    const QStringList paths = m_active->selectedPaths();
    if (paths.isEmpty())
        return;
    auto *mime = new QMimeData;
    QList<QUrl> urls;
    QByteArray gnome = cut ? "cut" : "copy";
    for (const QString &p : paths) {
        urls << QUrl::fromLocalFile(p);
        gnome += '\n' + QUrl::fromLocalFile(p).toEncoded();
    }
    mime->setUrls(urls);
    mime->setText(QDir::toNativeSeparators(paths.join(QLatin1Char('\n'))));
    // Interop so other file managers honour cut vs copy.
    mime->setData(QStringLiteral("x-special/gnome-copied-files"), gnome);
    QByteArray effect(4, '\0');
    effect[0] = cut ? 2 : 5; // DROPEFFECT_MOVE : DROPEFFECT_COPY|LINK
    mime->setData(QStringLiteral("Preferred DropEffect"), effect);
    if (cut)
        mime->setData(QString::fromLatin1(kCutMime), "1");
    QApplication::clipboard()->setMimeData(mime);
    statusBar()->showMessage(cut ? tr("%n item(s) cut", nullptr, int(paths.size()))
                                 : tr("%n item(s) copied", nullptr, int(paths.size())),
                             3000);
}

void MainWindow::paste()
{
    const QMimeData *mime = QApplication::clipboard()->mimeData();
    if (!mime || !mime->hasUrls())
        return;
    QStringList sources;
    for (const QUrl &url : mime->urls())
        if (url.isLocalFile())
            sources << url.toLocalFile();
    if (sources.isEmpty())
        return;

    bool cut = mime->hasFormat(QString::fromLatin1(kCutMime));
    const QByteArray effect = mime->data(QStringLiteral("Preferred DropEffect"));
    if (!effect.isEmpty() && (effect.at(0) & 2) && !(effect.at(0) & 1))
        cut = true;
    if (mime->data(QStringLiteral("x-special/gnome-copied-files")).startsWith("cut"))
        cut = true;

    transfer(sources, m_active->currentPath(), cut);
    if (cut)
        QApplication::clipboard()->clear();
}

void MainWindow::renameSelection()
{
    const QStringList paths = m_active->selectedPaths();
    if (paths.size() > 1) {
        showBatchRename(); // F2 on several items
        return;
    }
    if (paths.size() != 1)
        return;
    const QFileInfo fi(paths.first());
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Rename"), tr("New name:"), QLineEdit::Normal,
                                               fi.fileName(), &ok).trimmed();
    if (!ok || name.isEmpty() || name == fi.fileName())
        return;
    QString error;
    if (!m_ops->rename(fi.absoluteFilePath(), name, &error))
        QMessageBox::warning(this, tr("Rename failed"), error);
    else
        m_active->selectPath(fi.dir().filePath(name));
}

void MainWindow::trashSelection()
{
    const QStringList paths = m_active->selectedPaths();
    if (!paths.isEmpty())
        m_ops->moveToTrash(paths);
}

void MainWindow::deleteSelectionPermanently()
{
    const QStringList paths = m_active->selectedPaths();
    if (paths.isEmpty())
        return;
    const QString what = paths.size() == 1 ? QStringLiteral("\"%1\"").arg(QFileInfo(paths.first()).fileName())
                                           : tr("%n items", nullptr, int(paths.size()));
    const auto answer = QMessageBox::warning(
        this, tr("Delete permanently?"),
        tr("Permanently delete %1? This cannot be undone.").arg(what),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer == QMessageBox::Yes)
        m_ops->deletePermanently(paths);
}

void MainWindow::newFolder()
{
    QString created, error;
    if (!m_ops->createFolder(m_active->currentPath(), tr("New Folder"), &created, &error)) {
        QMessageBox::warning(this, tr("New Folder"), error);
        return;
    }
    m_active->selectPath(created);
}

void MainWindow::newFile()
{
    QString created, error;
    if (!m_ops->createFile(m_active->currentPath(), tr("New File.txt"), &created, &error)) {
        QMessageBox::warning(this, tr("New File"), error);
        return;
    }
    m_active->selectPath(created);
}

void MainWindow::showProperties()
{
    QStringList paths = m_active->selectedPaths();
    if (paths.isEmpty())
        paths << m_active->currentPath();
    (new PropertiesDialog(paths, this))->show();
}

// ----------------------------------------------------------- Phase 4 ----

void MainWindow::transfer(const QStringList &sources, const QString &dest, bool move)
{
    ConflictPolicy policy;
    if (!askConflictPolicy(this, sources, dest, move, &policy))
        return;
    if (move)
        m_ops->move(sources, dest, policy);
    else
        m_ops->copy(sources, dest, policy);
}

void MainWindow::openPath(const QString &path)
{
    if (QFileInfo(path).isDir())
        m_active->navigation()->navigateTo(path);
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void MainWindow::revealPath(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.exists()) {
        statusBar()->showMessage(tr("\"%1\" no longer exists").arg(QDir::toNativeSeparators(path)), 4000);
        return;
    }
    if (m_active->navigation()->navigateTo(fi.absolutePath()))
        m_active->selectPath(fi.absoluteFilePath());
    raise();
    activateWindow();
}

void MainWindow::showSearch()
{
    m_searchDock->show();
    m_searchDock->raise();
    m_searchPanel->focusQuery();
}

void MainWindow::showDuplicates()
{
    auto *dialog = new DuplicatesDialog(m_ops, m_active->currentPath(), this);
    connect(dialog, &DuplicatesDialog::revealRequested, this, &MainWindow::revealPath);
    dialog->show();
}

void MainWindow::showDiskUsage()
{
    auto *dialog = new DiskUsageDialog(m_active->currentPath(), this);
    connect(dialog, &DiskUsageDialog::openRequested, this, &MainWindow::openPath);
    connect(dialog, &DiskUsageDialog::revealRequested, this, &MainWindow::revealPath);
    dialog->show();
}

// ----------------------------------------------------------- Phase 5 ----

void MainWindow::showBatchRename()
{
    QStringList paths = m_active->selectedPaths();
    if (paths.isEmpty())
        return;
    // Rename in the order shown in the view, so numbering follows the sort order.
    std::sort(paths.begin(), paths.end(), [this](const QString &a, const QString &b) {
        const QModelIndex ia = m_active->model()->index(a), ib = m_active->model()->index(b);
        return ia.row() < ib.row();
    });
    BatchRenameDialog dialog(m_ops, paths, this);
    dialog.exec();
}

void MainWindow::showOrganizer()
{
    auto *dialog = new OrganizerDialog(m_organizer, m_active->currentPath(), this);
    dialog->show();
}
