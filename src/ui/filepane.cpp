#include "filepane.h"

#include "conflictprompt.h"
#include "navigationcontroller.h"
#include "services/fileopsservice.h"

#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFrame>
#include <QHeaderView>
#include <QKeyEvent>
#include <QListView>
#include <QMimeData>
#include <QMouseEvent>
#include <QStackedWidget>
#include <QStorageInfo>
#include <QTimer>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

using namespace fm;

FilePane::FilePane(FileOpsService *ops, QWidget *parent)
    : QWidget(parent)
    , m_ops(ops)
    , m_nav(new NavigationController(this))
    , m_model(new QFileSystemModel(this))
    , m_detailsView(new QTreeView)
    , m_listView(new QListView)
    , m_stack(new QStackedWidget)
    , m_indicator(new QFrame)
{
    // QFileSystemModel loads directories lazily on its own thread, which keeps
    // folders with 100k+ entries responsive. Writes go through FileOpsService.
    m_model->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System);
    m_model->setReadOnly(true);
    m_model->setNameFilterDisables(false);
    connect(m_model, &QFileSystemModel::directoryLoaded, this, &FilePane::contentsChanged);
    connect(m_model, &QFileSystemModel::rowsInserted, this, &FilePane::contentsChanged);
    connect(m_model, &QFileSystemModel::rowsRemoved, this, &FilePane::contentsChanged);

    m_detailsView->setModel(m_model);
    m_detailsView->setRootIsDecorated(false);
    m_detailsView->setItemsExpandable(false);
    m_detailsView->setSortingEnabled(true);
    m_detailsView->sortByColumn(0, Qt::AscendingOrder);
    m_detailsView->setUniformRowHeights(true);
    m_detailsView->header()->resizeSection(0, 300);

    m_listView->setModel(m_model);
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
        view->installEventFilter(this);
        view->viewport()->installEventFilter(this);
        connect(view, &QAbstractItemView::activated, this, &FilePane::activateIndex);
        connect(view, &QWidget::customContextMenuRequested, this, [this, view](const QPoint &pos) {
            const QModelIndex idx = view->indexAt(pos);
            if (idx.isValid() && !view->selectionModel()->isSelected(idx))
                view->setCurrentIndex(idx);
            else if (!idx.isValid())
                view->clearSelection();
            emit activated(this);
            emit contextMenuRequested(view->viewport()->mapToGlobal(pos));
        });
        connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FilePane::selectionChanged);
    }

    m_stack->addWidget(m_detailsView);
    m_stack->addWidget(m_listView);

    m_indicator->setFixedHeight(2);
    m_indicator->setAutoFillBackground(true);
    m_indicator->setBackgroundRole(QPalette::Highlight);
    m_indicator->hide();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_indicator);
    layout->addWidget(m_stack);

    connect(m_nav, &NavigationController::currentPathChanged, this, &FilePane::onPathChanged);
}

QString FilePane::currentPath() const
{
    return m_nav->currentPath();
}

QAbstractItemView *FilePane::currentView() const
{
    return m_viewMode == ViewMode::Details ? static_cast<QAbstractItemView *>(m_detailsView)
                                           : static_cast<QAbstractItemView *>(m_listView);
}

QStringList FilePane::selectedPaths() const
{
    QStringList paths;
    const QModelIndexList rows = currentView()->selectionModel()->selectedIndexes();
    for (const QModelIndex &idx : rows)
        if (idx.column() == 0)
            paths << m_model->filePath(idx);
    return paths;
}

int FilePane::itemCount() const
{
    return m_model->rowCount(currentView()->rootIndex());
}

void FilePane::onPathChanged(const QString &path)
{
    const QModelIndex root = m_model->setRootPath(path);
    m_detailsView->setRootIndex(root);
    m_listView->setRootIndex(root);
    m_detailsView->clearSelection();
    m_listView->clearSelection();
    if (!m_filter.isEmpty())
        setNameFilter(QString());
    emit pathChanged(path);
    emit contentsChanged();
}

void FilePane::activateIndex(const QModelIndex &index)
{
    const QString path = m_model->filePath(index);
    if (QFileInfo(path).isDir())
        m_nav->navigateTo(path);
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void FilePane::setViewMode(ViewMode mode)
{
    QAbstractItemView *old = currentView();
    const QModelIndexList selection = old->selectionModel()->selectedIndexes();
    m_viewMode = mode;
    switch (mode) {
    case ViewMode::Details:
        m_stack->setCurrentWidget(m_detailsView);
        break;
    case ViewMode::List:
        m_listView->setViewMode(QListView::ListMode);
        m_listView->setFlow(QListView::TopToBottom);
        m_listView->setIconSize(QSize(16, 16));
        m_listView->setGridSize(QSize());
        m_stack->setCurrentWidget(m_listView);
        break;
    case ViewMode::Icons:
        m_listView->setViewMode(QListView::IconMode);
        m_listView->setFlow(QListView::LeftToRight);
        m_listView->setIconSize(QSize(48, 48));
        m_listView->setGridSize(QSize(96, 84));
        m_listView->setWordWrap(true);
        m_stack->setCurrentWidget(m_listView);
        break;
    }
    QAbstractItemView *now = currentView();
    if (now != old) {
        now->clearSelection();
        for (const QModelIndex &idx : selection)
            if (idx.column() == 0)
                now->selectionModel()->select(idx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    emit selectionChanged();
}

void FilePane::setShowHidden(bool show)
{
    const QDir::Filters f = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    m_model->setFilter(show ? f | QDir::Hidden : f);
}

void FilePane::setNameFilter(const QString &text)
{
    m_filter = text;
    if (text.isEmpty())
        m_model->setNameFilters({});
    else if (text.contains(QLatin1Char('*')) || text.contains(QLatin1Char('?')))
        m_model->setNameFilters({text});
    else
        m_model->setNameFilters({QStringLiteral("*%1*").arg(text)});
}

void FilePane::selectPath(const QString &path, int attempt)
{
    // The model fills in asynchronously; retry briefly until the row exists.
    const QModelIndex idx = m_model->index(path);
    if (idx.isValid()) {
        QAbstractItemView *v = currentView();
        v->setCurrentIndex(idx);
        v->scrollTo(idx);
        v->setFocus();
    } else if (attempt < 20) {
        QTimer::singleShot(50, this, [this, path, attempt] { selectPath(path, attempt + 1); });
    }
}

void FilePane::focusView()
{
    currentView()->setFocus();
}

void FilePane::setActiveIndicator(bool visible)
{
    m_indicator->setVisible(visible);
}

bool FilePane::eventFilter(QObject *watched, QEvent *event)
{
    const bool isView = watched == m_detailsView || watched == m_listView;
    const bool isViewport = watched == m_detailsView->viewport() || watched == m_listView->viewport();

    if (isView && event->type() == QEvent::FocusIn)
        emit activated(this);
    if (isView && m_tabSwitchesPane && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Tab && ke->modifiers() == Qt::NoModifier) {
            emit switchPaneRequested();
            return true;
        }
    }

    if (isViewport) {
        switch (event->type()) {
        case QEvent::MouseButtonPress: {
            emit activated(this);
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::MiddleButton) {
                const QModelIndex idx = currentView()->indexAt(me->position().toPoint());
                if (idx.isValid() && m_model->isDir(idx)) {
                    emit openInNewTabRequested(m_model->filePath(idx));
                    return true;
                }
            }
            break;
        }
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
            handleDrop(static_cast<QDropEvent *>(event));
            return true;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FilePane::handleDrop(QDropEvent *event)
{
    QString dest = currentPath();
    const QModelIndex idx = currentView()->indexAt(event->position().toPoint());
    if (idx.isValid() && m_model->isDir(idx))
        dest = m_model->filePath(idx);

    QStringList sources;
    for (const QUrl &url : event->mimeData()->urls())
        if (url.isLocalFile() && QFileInfo(url.toLocalFile()).absolutePath() != dest
            && url.toLocalFile() != dest)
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

    // Report Copy back to the drag source so a view never deletes rows itself.
    event->setDropAction(Qt::CopyAction);
    event->accept();

    // Ask about name clashes after the drop returns: a modal dialog inside a
    // drop handler would block the drag source (notably on Windows).
    QTimer::singleShot(0, this, [this, sources, dest, isMove] {
        ConflictPolicy policy;
        if (!askConflictPolicy(this, sources, dest, isMove, &policy))
            return;
        if (isMove)
            m_ops->move(sources, dest, policy);
        else
            m_ops->copy(sources, dest, policy);
    });
    emit activated(this);
}
