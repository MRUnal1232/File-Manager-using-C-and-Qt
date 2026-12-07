#pragma once

#include <QTreeWidget>

namespace fm { class BookmarkStore; }

// Sidebar list of standard folders, bookmarks and drives.
class PlacesPanel : public QTreeWidget
{
    Q_OBJECT
public:
    explicit PlacesPanel(fm::BookmarkStore *bookmarks, QWidget *parent = nullptr);

    void setCurrentPath(const QString &path);

signals:
    void navigateRequested(const QString &path);
    void openInNewTabRequested(const QString &path);

private:
    void rebuild();
    void refreshDrives();
    void showMenu(const QPoint &pos);
    QTreeWidgetItem *addSection(const QString &title);
    QTreeWidgetItem *addEntry(QTreeWidgetItem *section, const QString &name, const QString &path,
                              const QIcon &icon);

    fm::BookmarkStore *m_bookmarks;
    QTreeWidgetItem *m_places = nullptr;
    QTreeWidgetItem *m_bookmarkSection = nullptr;
    QTreeWidgetItem *m_drives = nullptr;
    QStringList m_driveRoots;
    QString m_currentPath;
};
