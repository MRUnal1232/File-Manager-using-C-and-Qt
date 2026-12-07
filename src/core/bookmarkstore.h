#pragma once

#include <QList>
#include <QObject>
#include <QString>

class QSettings;

namespace fm {

struct Bookmark
{
    QString name;
    QString path;
};

// Ordered list of bookmarked folders, persisted through QSettings.
class BookmarkStore : public QObject
{
    Q_OBJECT
public:
    explicit BookmarkStore(QObject *parent = nullptr);

    QList<Bookmark> bookmarks() const { return m_items; }
    int indexOf(const QString &path) const;
    bool contains(const QString &path) const { return indexOf(path) >= 0; }

    // Adds a folder. Name defaults to the folder's name. Returns false if
    // the path is not a folder or is already bookmarked.
    bool add(const QString &path, const QString &name = {});
    bool remove(const QString &path);
    bool rename(const QString &path, const QString &newName);
    bool move(int from, int to);

    void load(QSettings &settings);
    void save(QSettings &settings) const;

signals:
    void changed();

private:
    QList<Bookmark> m_items;
};

} // namespace fm
