#include "placespanel.h"

#include "bookmarkstore.h"

#include <QDir>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QHeaderView>
#include <QInputDialog>
#include <QMenu>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStyle>
#include <QTimer>

namespace {
constexpr int kPathRole = Qt::UserRole + 1;
constexpr int kBookmarkRole = Qt::UserRole + 2;

QStringList driveRoots()
{
    QStringList roots;
    for (const QStorageInfo &s : QStorageInfo::mountedVolumes()) {
        if (!s.isValid() || !s.isReady())
            continue;
#if !defined(Q_OS_WIN)
        // Skip pseudo/system mounts; keep / and removable or user mounts.
        const QString root = s.rootPath();
        if (root != QLatin1String("/") && !root.startsWith(QLatin1String("/media/"))
            && !root.startsWith(QLatin1String("/run/media/")) && !root.startsWith(QLatin1String("/mnt/"))
            && !root.startsWith(QLatin1String("/Volumes/")))
            continue;
#endif
        roots << s.rootPath();
    }
    return roots;
}
} // namespace

PlacesPanel::PlacesPanel(fm::BookmarkStore *bookmarks, QWidget *parent)
    : QTreeWidget(parent)
    , m_bookmarks(bookmarks)
{
    setHeaderHidden(true);
    setRootIsDecorated(false);
    setIndentation(10);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setFrameShape(QFrame::NoFrame);

    connect(this, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
        const QString path = item->data(0, kPathRole).toString();
        if (!path.isEmpty())
            emit navigateRequested(path);
    });
    connect(this, &QWidget::customContextMenuRequested, this, &PlacesPanel::showMenu);
    connect(m_bookmarks, &fm::BookmarkStore::changed, this, &PlacesPanel::rebuild);

    auto *timer = new QTimer(this); // pick up USB drives being plugged in / removed
    connect(timer, &QTimer::timeout, this, &PlacesPanel::refreshDrives);
    timer->start(5000);

    rebuild();
}

QTreeWidgetItem *PlacesPanel::addSection(const QString &title)
{
    auto *item = new QTreeWidgetItem(this, {title});
    QFont f = item->font(0);
    f.setBold(true);
    item->setFont(0, f);
    item->setFlags(Qt::ItemIsEnabled);
    item->setExpanded(true);
    return item;
}

QTreeWidgetItem *PlacesPanel::addEntry(QTreeWidgetItem *section, const QString &name, const QString &path,
                                       const QIcon &icon)
{
    auto *item = new QTreeWidgetItem(section, {name});
    item->setIcon(0, icon);
    item->setToolTip(0, QDir::toNativeSeparators(path));
    item->setData(0, kPathRole, path);
    return item;
}

void PlacesPanel::rebuild()
{
    clear();
    const QFileIconProvider icons;

    m_places = addSection(tr("Places"));
    addEntry(m_places, tr("Home"), QDir::homePath(), style()->standardIcon(QStyle::SP_DirHomeIcon));
    const QList<QPair<QStandardPaths::StandardLocation, QString>> standard = {
        {QStandardPaths::DesktopLocation, tr("Desktop")},
        {QStandardPaths::DocumentsLocation, tr("Documents")},
        {QStandardPaths::DownloadLocation, tr("Downloads")},
        {QStandardPaths::PicturesLocation, tr("Pictures")},
        {QStandardPaths::MusicLocation, tr("Music")},
        {QStandardPaths::MoviesLocation, tr("Videos")},
    };
    for (const auto &[loc, name] : standard) {
        const QString path = QStandardPaths::writableLocation(loc);
        if (!path.isEmpty() && path != QDir::homePath() && QFileInfo(path).isDir())
            addEntry(m_places, name, path, icons.icon(QFileInfo(path)));
    }

    m_bookmarkSection = addSection(tr("Bookmarks"));
    const auto bookmarks = m_bookmarks->bookmarks();
    if (bookmarks.isEmpty()) {
        auto *hint = new QTreeWidgetItem(m_bookmarkSection, {tr("Ctrl+D bookmarks a folder")});
        hint->setFlags(Qt::NoItemFlags);
    }
    for (const fm::Bookmark &b : bookmarks) {
        QTreeWidgetItem *item = addEntry(m_bookmarkSection, b.name, b.path, style()->standardIcon(QStyle::SP_DirLinkIcon));
        item->setData(0, kBookmarkRole, true);
        if (!QFileInfo(b.path).isDir())
            item->setDisabled(true);
    }

    m_drives = addSection(tr("Drives"));
    m_driveRoots = driveRoots();
    for (const QString &root : m_driveRoots) {
        const QStorageInfo s(root);
        QString name = s.displayName();
#if defined(Q_OS_WIN)
        const QString letter = QDir::toNativeSeparators(root).chopped(1);
        name = s.name().isEmpty() ? tr("Local Disk (%1)").arg(letter) : QStringLiteral("%1 (%2)").arg(s.name(), letter);
#endif
        if (name.isEmpty() || name == QLatin1String("/"))
            name = root == QLatin1String("/") ? tr("File System") : root;
        addEntry(m_drives, name, root, style()->standardIcon(QStyle::SP_DriveHDIcon));
    }
    setCurrentPath(m_currentPath);
}

void PlacesPanel::refreshDrives()
{
    if (driveRoots() != m_driveRoots)
        rebuild();
}

void PlacesPanel::setCurrentPath(const QString &path)
{
    m_currentPath = path;
    QTreeWidgetItem *match = nullptr;
    for (QTreeWidgetItem *section : {m_places, m_bookmarkSection, m_drives}) {
        if (!section)
            continue;
        for (int i = 0; i < section->childCount(); ++i) {
            QTreeWidgetItem *item = section->child(i);
            if (QDir::cleanPath(item->data(0, kPathRole).toString()) == QDir::cleanPath(path))
                match = item;
        }
    }
    const QSignalBlocker block(this);
    setCurrentItem(match);
    if (!match)
        clearSelection();
}

void PlacesPanel::showMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = itemAt(pos);
    if (!item)
        return;
    const QString path = item->data(0, kPathRole).toString();
    if (path.isEmpty())
        return;
    QMenu menu(this);
    menu.addAction(tr("Open"), this, [this, path] { emit navigateRequested(path); });
    menu.addAction(tr("Open in New Tab"), this, [this, path] { emit openInNewTabRequested(path); });
    if (item->data(0, kBookmarkRole).toBool()) {
        menu.addSeparator();
        const int index = m_bookmarks->indexOf(path);
        menu.addAction(tr("Rename Bookmark…"), this, [this, path, item] {
            bool ok = false;
            const QString name = QInputDialog::getText(this, tr("Rename Bookmark"), tr("Name:"),
                                                       QLineEdit::Normal, item->text(0), &ok);
            if (ok)
                m_bookmarks->rename(path, name);
        });
        QAction *up = menu.addAction(tr("Move Up"), this, [this, index] { m_bookmarks->move(index, index - 1); });
        up->setEnabled(index > 0);
        QAction *down = menu.addAction(tr("Move Down"), this, [this, index] { m_bookmarks->move(index, index + 1); });
        down->setEnabled(index < m_bookmarks->bookmarks().size() - 1);
        menu.addAction(tr("Remove Bookmark"), this, [this, path] { m_bookmarks->remove(path); });
    } else {
        menu.addAction(tr("Add to Bookmarks"), this, [this, path] { m_bookmarks->add(path); })
            ->setEnabled(!m_bookmarks->contains(path));
    }
    menu.exec(viewport()->mapToGlobal(pos));
}
