#include "mainwindow.h"

#include "navigationcontroller.h"
#include "operationqueuewidget.h"
#include "pathbar.h"
#include "propertiesdialog.h"
#include "services/fileopsservice.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStorageInfo>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QTreeView>
#include <QUrl>

using namespace fm;

namespace {
const char kCutMime[] = "application/x-qfm-cut";
}

MainWindow::MainWindow(const QString &startPath, QWidget *parent)
    : QMainWindow(parent)
    , m_nav(new NavigationController(this))
    , m_ops(new FileOpsService(this))
{
    setWindowTitle(tr("File Manager"));
    resize(1100, 700);

    createModels();
    createViews();
    createActions();
    createMenusAndToolbar();

    connect(m_nav, &NavigationController::currentPathChanged, this, &MainWindow::onPathChanged);
    connect(m_nav, &NavigationController::historyChanged, this, &MainWindow::updateActions);
    connect(m_ops, &FileOpsService::undoAvailableChanged, this, &MainWindow::updateActions);
    connect(m_ops, &FileOpsService::operationFinished, this, [this](const OperationInfo &info) {
        updateStatus();
        if (info.state == OperationState::CompletedWithErrors || info.state == OperationState::Failed) {
            m_queueDock->show();
            statusBar()->showMessage(tr("%1: %n error(s)", nullptr, int(info.errors.size()))
                                         .arg(info.description()), 8000);
        }
    });
    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, &MainWindow::updateActions);

    restoreSettings();
    if (!m_nav->navigateTo(startPath.isEmpty() ? QDir::homePath() : startPath))
        m_nav->home();
    updateActions();
}

MainWindow::~MainWindow() = default;

// ---------------------------------------------------------------- setup ----

void MainWindow::createModels()
{
    m_dirModel = new QFileSystemModel(this);
    m_dirModel->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Drives);
    m_dirModel->setReadOnly(true);
    m_dirModel->setRootPath(QString());

    // QFileSystemModel loads directories lazily on its own thread, which keeps
    // folders with 100k+ entries responsive.
    m_fileModel = new QFileSystemModel(this);
    m_fileModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System);
    m_fileModel->setReadOnly(true); // all writes go through FileOpsService
    m_fileModel->setNameFilterDisables(false);
    connect(m_fileModel, &QFileSystemModel::directoryLoaded, this, &MainWindow::updateStatus);
    connect(m_fileModel, &QFileSystemModel::rowsInserted, this, &MainWindow::updateStatus);
    connect(m_fileModel, &QFileSystemModel::rowsRemoved, this, &MainWindow::updateStatus);
}

void MainWindow::createViews()
{
    m_tree = new QTreeView;
    m_tree->setModel(m_dirModel);
    m_tree->setHeaderHidden(true);
    for (int c = 1; c < m_dirModel->columnCount(); ++c)
        m_tree->hideColumn(c);
    m_tree->setAcceptDrops(true);
    m_tree->viewport()->installEventFilter(this);
    connect(m_tree, &QTreeView::clicked, this, [this](const QModelIndex &idx) {
        m_nav->navigateTo(m_dirModel->filePath(idx));
    });

    m_detailsView = new QTreeView;
    m_detailsView->setModel(m_fileModel);
    m_detailsView->setRootIsDecorated(false);
    m_detailsView->setItemsExpandable(false);
    m_detailsView->setSortingEnabled(true);
    m_detailsView->sortByColumn(0, Qt::AscendingOrder);
    m_detailsView->setUniformRowHeights(true);
    m_detailsView->header()->resizeSection(0, 320);

    m_listView = new QListView;
    m_listView->setModel(m_fileModel);
    m_listView->setWrapping(true);
    m_listView->setResizeMode(QListView::Adjust);

    for (QAbstractItemView *view : {static_cast<QAbstractItemView *>(m_detailsView),
                                    static_cast<QAbstractItemView *>(m_listView)}) {
        view->setSelectionMode(QAbstractItemView::ExtendedSelection);
        view->setEditTriggers(QAbstractItemView::NoEditTriggers);
        view->setDragEnabled(true);
        view->setAcceptDrops(true);
        view->setDropIndicatorShown(true);
        view->setContextMenuPolicy(Qt::CustomContextMenu);
        view->viewport()->installEventFilter(this);
        connect(view, &QAbstractItemView::activated, this, &MainWindow::activateIndex);
        connect(view, &QWidget::customContextMenuRequested, this, &MainWindow::showContextMenu);
    }

    m_viewStack = new QStackedWidget;
    m_viewStack->addWidget(m_detailsView);
    m_viewStack->addWidget(m_listView);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->addWidget(m_tree);
    splitter->addWidget(m_viewStack);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({260, 840});
    setCentralWidget(splitter);

    m_queueWidget = new OperationQueueWidget(m_ops, this);
    m_queueDock = new QDockWidget(tr("Operations"), this);
    m_queueDock->setObjectName(QStringLiteral("operationsDock"));
    m_queueDock->setWidget(m_queueWidget);
    addDockWidget(Qt::BottomDockWidgetArea, m_queueDock);
    m_queueDock->hide();
    connect(m_ops, &FileOpsService::operationAdded, m_queueDock, &QWidget::show);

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

    m_backAct = new QAction(style()->standardIcon(QStyle::SP_ArrowBack), tr("Back"), this);
    m_backAct->setShortcuts(QKeySequence::Back);
    connect(m_backAct, &QAction::triggered, m_nav, &NavigationController::back);
    m_forwardAct = new QAction(style()->standardIcon(QStyle::SP_ArrowForward), tr("Forward"), this);
    m_forwardAct->setShortcuts(QKeySequence::Forward);
    connect(m_forwardAct, &QAction::triggered, m_nav, &NavigationController::forward);
    m_upAct = new QAction(style()->standardIcon(QStyle::SP_ArrowUp), tr("Up"), this);
    m_upAct->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Up));
    connect(m_upAct, &QAction::triggered, m_nav, &NavigationController::up);
    m_homeAct = new QAction(style()->standardIcon(QStyle::SP_DirHomeIcon), tr("Home"), this);
    m_homeAct->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Home));
    connect(m_homeAct, &QAction::triggered, m_nav, &NavigationController::home);

    m_openAct = make(tr("Open"), none, {}, &MainWindow::openSelection);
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
    m_undoAct = make(tr("Undo"), none, QKeySequence::Undo, &MainWindow::undo);

    // File actions only fire while the file views have focus, so Ctrl+C or
    // Delete in the path bar / filter box keep their text-editing meaning.
    for (QAction *a : {m_openAct, m_copyAct, m_cutAct, m_pasteAct, m_renameAct, m_trashAct, m_deleteAct,
                       m_propertiesAct}) {
        a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        m_viewStack->addAction(a);
    }

    m_showHiddenAct = new QAction(tr("Show Hidden Files"), this);
    m_showHiddenAct->setCheckable(true);
    m_showHiddenAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));
    connect(m_showHiddenAct, &QAction::toggled, this, [this](bool on) {
        QDir::Filters f = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
        m_fileModel->setFilter(on ? f | QDir::Hidden : f);
        QDir::Filters d = QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Drives;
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
    connect(m_detailsAct, &QAction::triggered, this, [this] { setViewMode(ViewMode::Details); });
    connect(m_listAct, &QAction::triggered, this, [this] { setViewMode(ViewMode::List); });
    connect(m_iconsAct, &QAction::triggered, this, [this] { setViewMode(ViewMode::Icons); });

    m_editPathAct = new QAction(tr("Edit Location"), this);
    m_editPathAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    m_filterAct = new QAction(tr("Filter"), this);
    m_filterAct->setShortcut(QKeySequence::Find);

    for (QAbstractItemView *view : {static_cast<QAbstractItemView *>(m_detailsView),
                                    static_cast<QAbstractItemView *>(m_listView)}) {
        connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
            updateActions();
            updateStatus();
        });
    }
}

void MainWindow::createMenusAndToolbar()
{
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(m_newFolderAct);
    fileMenu->addAction(m_newFileAct);
    fileMenu->addSeparator();
    fileMenu->addAction(m_openAct);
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
    editMenu->addAction(m_renameAct);
    editMenu->addAction(m_trashAct);
    editMenu->addAction(m_deleteAct);
    editMenu->addSeparator();
    editMenu->addAction(tr("Select All"), this, [this] { currentView()->selectAll(); });

    QMenu *viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(m_detailsAct);
    viewMenu->addAction(m_listAct);
    viewMenu->addAction(m_iconsAct);
    viewMenu->addSeparator();
    viewMenu->addAction(m_showHiddenAct);
    viewMenu->addAction(m_queueDock->toggleViewAction());

    QMenu *goMenu = menuBar()->addMenu(tr("&Go"));
    goMenu->addAction(m_backAct);
    goMenu->addAction(m_forwardAct);
    goMenu->addAction(m_upAct);
    goMenu->addAction(m_homeAct);
    goMenu->addAction(m_editPathAct);
    m_recentMenu = goMenu->addMenu(tr("Recent Locations"));
    connect(m_recentMenu, &QMenu::aboutToShow, this, [this] {
        m_recentMenu->clear();
        for (const QString &p : m_nav->recentLocations())
            m_recentMenu->addAction(QDir::toNativeSeparators(p), this, [this, p] { m_nav->navigateTo(p); });
    });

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
        if (!m_nav->navigateTo(p))
            QMessageBox::warning(this, tr("Location not found"),
                                 tr("\"%1\" is not a folder.").arg(QDir::toNativeSeparators(p)));
    });
    connect(m_editPathAct, &QAction::triggered, m_pathBar, &PathBar::startEditing);

    m_filterEdit = new QLineEdit(tb);
    m_filterEdit->setPlaceholderText(tr("Filter this folder"));
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->setMaximumWidth(220);
    tb->addWidget(m_filterEdit);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &MainWindow::applyFilter);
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
}

void MainWindow::restoreSettings()
{
    QSettings s;
    restoreGeometry(s.value(QStringLiteral("window/geometry")).toByteArray());
    m_showHiddenAct->setChecked(s.value(QStringLiteral("view/showHidden"), false).toBool());
    const int mode = s.value(QStringLiteral("view/mode"), 0).toInt();
    setViewMode(static_cast<ViewMode>(qBound(0, mode, 2)));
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
    QSettings s;
    s.setValue(QStringLiteral("window/geometry"), saveGeometry());
    s.setValue(QStringLiteral("view/showHidden"), m_showHiddenAct->isChecked());
    s.setValue(QStringLiteral("view/mode"), static_cast<int>(m_viewMode));
    event->accept();
}

// ----------------------------------------------------------- navigation ----

void MainWindow::onPathChanged(const QString &path)
{
    const QModelIndex root = m_fileModel->setRootPath(path);
    m_detailsView->setRootIndex(root);
    m_listView->setRootIndex(root);
    m_detailsView->clearSelection();
    m_listView->clearSelection();

    const QModelIndex treeIdx = m_dirModel->index(path);
    m_tree->setCurrentIndex(treeIdx);
    m_tree->expand(treeIdx);
    m_tree->scrollTo(treeIdx);

    m_pathBar->setPath(path);
    if (!m_filterEdit->text().isEmpty())
        m_filterEdit->clear();
    const QString name = QDir(path).dirName();
    setWindowTitle(tr("%1 — File Manager").arg(name.isEmpty() ? QDir::toNativeSeparators(path) : name));
    updateActions();
    updateStatus();
}

void MainWindow::activateIndex(const QModelIndex &index)
{
    const QString path = m_fileModel->filePath(index);
    if (QFileInfo(path).isDir())
        m_nav->navigateTo(path);
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void MainWindow::openSelection()
{
    const QStringList paths = selectedPaths();
    if (paths.size() == 1 && QFileInfo(paths.first()).isDir()) {
        m_nav->navigateTo(paths.first());
        return;
    }
    for (const QString &p : paths)
        if (!QFileInfo(p).isDir())
            QDesktopServices::openUrl(QUrl::fromLocalFile(p));
}

void MainWindow::setViewMode(ViewMode mode)
{
    QAbstractItemView *old = currentView();
    const QModelIndexList selection = old->selectionModel()->selectedIndexes();
    m_viewMode = mode;
    switch (mode) {
    case ViewMode::Details:
        m_viewStack->setCurrentWidget(m_detailsView);
        m_detailsAct->setChecked(true);
        break;
    case ViewMode::List:
        m_listView->setViewMode(QListView::ListMode);
        m_listView->setFlow(QListView::TopToBottom);
        m_listView->setIconSize(QSize(16, 16));
        m_listView->setGridSize(QSize());
        m_viewStack->setCurrentWidget(m_listView);
        m_listAct->setChecked(true);
        break;
    case ViewMode::Icons:
        m_listView->setViewMode(QListView::IconMode);
        m_listView->setFlow(QListView::LeftToRight);
        m_listView->setIconSize(QSize(48, 48));
        m_listView->setGridSize(QSize(96, 84));
        m_listView->setWordWrap(true);
        m_viewStack->setCurrentWidget(m_listView);
        m_iconsAct->setChecked(true);
        break;
    }
    QAbstractItemView *now = currentView();
    if (now != old) {
        now->clearSelection();
        for (const QModelIndex &idx : selection)
            if (idx.column() == 0)
                now->selectionModel()->select(idx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    updateActions();
}

void MainWindow::applyFilter(const QString &text)
{
    if (text.isEmpty())
        m_fileModel->setNameFilters({});
    else if (text.contains(QLatin1Char('*')) || text.contains(QLatin1Char('?')))
        m_fileModel->setNameFilters({text});
    else
        m_fileModel->setNameFilters({QStringLiteral("*%1*").arg(text)});
}

// ------------------------------------------------------------ selection ----

QAbstractItemView *MainWindow::currentView() const
{
    return m_viewMode == ViewMode::Details ? static_cast<QAbstractItemView *>(m_detailsView)
                                           : static_cast<QAbstractItemView *>(m_listView);
}

QStringList MainWindow::selectedPaths() const
{
    QStringList paths;
    const QModelIndexList rows = currentView()->selectionModel()->selectedIndexes();
    for (const QModelIndex &idx : rows)
        if (idx.column() == 0)
            paths << m_fileModel->filePath(idx);
    return paths;
}

void MainWindow::selectPath(const QString &path, int attempt)
{
    // The model fills in asynchronously; retry briefly until the row exists.
    const QModelIndex idx = m_fileModel->index(path);
    if (idx.isValid()) {
        QAbstractItemView *v = currentView();
        v->setCurrentIndex(idx);
        v->scrollTo(idx);
        v->setFocus();
    } else if (attempt < 20) {
        QTimer::singleShot(50, this, [this, path, attempt] { selectPath(path, attempt + 1); });
    }
}

void MainWindow::updateActions()
{
    if (!m_undoAct || !m_pasteAct)
        return;
    m_backAct->setEnabled(m_nav->canGoBack());
    m_forwardAct->setEnabled(m_nav->canGoForward());
    m_upAct->setEnabled(m_nav->canGoUp());

    const int n = int(selectedPaths().size());
    m_openAct->setEnabled(n > 0);
    m_copyAct->setEnabled(n > 0);
    m_cutAct->setEnabled(n > 0);
    m_renameAct->setEnabled(n == 1);
    m_trashAct->setEnabled(n > 0);
    m_deleteAct->setEnabled(n > 0);
    m_propertiesAct->setEnabled(true);

    const QMimeData *mime = QApplication::clipboard()->mimeData();
    m_pasteAct->setEnabled(mime && mime->hasUrls());

    m_undoAct->setEnabled(m_ops->canUndo());
    m_undoAct->setText(m_ops->canUndo() ? tr("Undo %1").arg(m_ops->undoLabel()) : tr("Undo"));
}

void MainWindow::updateStatus()
{
    if (!m_statusItems || !m_statusSpace)
        return; // models can emit while the window is still being built
    const QModelIndex root = currentView()->rootIndex();
    const int count = m_fileModel->rowCount(root);
    const QStringList sel = selectedPaths();
    QString text = tr("%n item(s)", nullptr, count);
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

    const QStorageInfo storage(m_nav->currentPath());
    if (storage.isValid())
        m_statusSpace->setText(tr("%1 free of %2")
                                   .arg(formatBytes(storage.bytesAvailable()), formatBytes(storage.bytesTotal())));
}

// ------------------------------------------------------- file commands ----

void MainWindow::copySelection(bool cut)
{
    const QStringList paths = selectedPaths();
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

    const QString dest = m_nav->currentPath();
    if (cut) {
        m_ops->move(sources, dest);
        QApplication::clipboard()->clear();
    } else {
        m_ops->copy(sources, dest);
    }
}

void MainWindow::renameSelection()
{
    const QStringList paths = selectedPaths();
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
        selectPath(fi.dir().filePath(name));
}

void MainWindow::trashSelection()
{
    const QStringList paths = selectedPaths();
    if (!paths.isEmpty())
        m_ops->moveToTrash(paths);
}

void MainWindow::deleteSelectionPermanently()
{
    const QStringList paths = selectedPaths();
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
    if (!m_ops->createFolder(m_nav->currentPath(), tr("New Folder"), &created, &error)) {
        QMessageBox::warning(this, tr("New Folder"), error);
        return;
    }
    selectPath(created);
}

void MainWindow::newFile()
{
    QString created, error;
    if (!m_ops->createFile(m_nav->currentPath(), tr("New File.txt"), &created, &error)) {
        QMessageBox::warning(this, tr("New File"), error);
        return;
    }
    selectPath(created);
}

void MainWindow::showProperties()
{
    QStringList paths = selectedPaths();
    if (paths.isEmpty())
        paths << m_nav->currentPath();
    (new PropertiesDialog(paths, this))->show();
}

void MainWindow::undo()
{
    if (m_ops->canUndo())
        m_ops->undo();
}

void MainWindow::showContextMenu(const QPoint &pos)
{
    QAbstractItemView *view = currentView();
    const QModelIndex idx = view->indexAt(pos);
    if (idx.isValid() && !view->selectionModel()->isSelected(idx))
        view->setCurrentIndex(idx);
    else if (!idx.isValid())
        view->clearSelection();
    updateActions();

    QMenu menu(this);
    if (!selectedPaths().isEmpty()) {
        menu.addAction(m_openAct);
        menu.addSeparator();
        menu.addAction(m_cutAct);
        menu.addAction(m_copyAct);
        menu.addAction(m_pasteAct);
        menu.addSeparator();
        menu.addAction(m_renameAct);
        menu.addAction(m_trashAct);
        menu.addAction(m_deleteAct);
    } else {
        menu.addAction(m_newFolderAct);
        menu.addAction(m_newFileAct);
        menu.addAction(m_pasteAct);
        menu.addAction(m_undoAct);
    }
    menu.addSeparator();
    menu.addAction(m_propertiesAct);
    menu.exec(view->viewport()->mapToGlobal(pos));
}

// --------------------------------------------------------- drag & drop ----

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    QAbstractItemView *view = nullptr;
    if (watched == m_detailsView->viewport())
        view = m_detailsView;
    else if (watched == m_listView->viewport())
        view = m_listView;
    else if (watched == m_tree->viewport())
        view = m_tree;

    if (view) {
        switch (event->type()) {
        case QEvent::DragEnter:
        case QEvent::DragMove: {
            auto *e = static_cast<QDropEvent *>(event);
            if (e->mimeData()->hasUrls()) {
                e->acceptProposedAction();
                return true;
            }
            break;
        }
        case QEvent::Drop:
            handleDrop(view, static_cast<QDropEvent *>(event));
            return true;
        default:
            break;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::handleDrop(QAbstractItemView *view, QDropEvent *event)
{
    QString dest;
    const QModelIndex idx = view->indexAt(event->position().toPoint());
    auto *model = static_cast<QFileSystemModel *>(view->model());
    if (idx.isValid() && model->isDir(idx))
        dest = model->filePath(idx);
    else if (view == m_tree)
        return;
    else
        dest = m_nav->currentPath();

    QStringList sources;
    for (const QUrl &url : event->mimeData()->urls())
        if (url.isLocalFile() && QFileInfo(url.toLocalFile()).absolutePath() != dest)
            sources << url.toLocalFile();
    if (sources.isEmpty())
        return;

    // Ctrl = copy, Shift = move, otherwise move within a volume, copy across.
    const Qt::KeyboardModifiers mods = event->modifiers();
    bool isMove;
    if (mods & Qt::ControlModifier)
        isMove = false;
    else if (mods & Qt::ShiftModifier)
        isMove = true;
    else
        isMove = QStorageInfo(sources.first()).rootPath() == QStorageInfo(dest).rootPath();

    if (isMove)
        m_ops->move(sources, dest);
    else
        m_ops->copy(sources, dest);

    // Report Copy back to the drag source so a view never deletes rows itself.
    event->setDropAction(Qt::CopyAction);
    event->accept();
}
