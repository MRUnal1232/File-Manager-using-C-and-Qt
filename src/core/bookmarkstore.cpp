#include "bookmarkstore.h"

#include "navigationcontroller.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace fm {

namespace {
Qt::CaseSensitivity pathCase()
{
#if defined(Q_OS_WIN) || defined(Q_OS_DARWIN)
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

QString defaultName(const QString &path)
{
    const QString name = QDir(path).dirName();
    return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
}
} // namespace

BookmarkStore::BookmarkStore(QObject *parent)
    : QObject(parent)
{
}

int BookmarkStore::indexOf(const QString &path) const
{
    const QString p = NavigationController::normalize(path);
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items.at(i).path.compare(p, pathCase()) == 0)
            return i;
    return -1;
}

bool BookmarkStore::add(const QString &path, const QString &name)
{
    const QString p = NavigationController::normalize(path);
    if (p.isEmpty() || !QFileInfo(p).isDir() || contains(p))
        return false;
    const QString trimmed = name.trimmed();
    m_items.append({trimmed.isEmpty() ? defaultName(p) : trimmed, p});
    emit changed();
    return true;
}

bool BookmarkStore::remove(const QString &path)
{
    const int i = indexOf(path);
    if (i < 0)
        return false;
    m_items.removeAt(i);
    emit changed();
    return true;
}

bool BookmarkStore::rename(const QString &path, const QString &newName)
{
    const int i = indexOf(path);
    const QString trimmed = newName.trimmed();
    if (i < 0 || trimmed.isEmpty())
        return false;
    m_items[i].name = trimmed;
    emit changed();
    return true;
}

bool BookmarkStore::move(int from, int to)
{
    if (from < 0 || from >= m_items.size() || to < 0 || to >= m_items.size() || from == to)
        return false;
    m_items.move(from, to);
    emit changed();
    return true;
}

void BookmarkStore::load(QSettings &settings)
{
    m_items.clear();
    const int n = settings.beginReadArray(QStringLiteral("bookmarks"));
    for (int i = 0; i < n; ++i) {
        settings.setArrayIndex(i);
        const QString path = settings.value(QStringLiteral("path")).toString();
        const QString name = settings.value(QStringLiteral("name")).toString();
        // Keep bookmarks to folders that are temporarily missing (unplugged drives).
        if (!path.isEmpty() && indexOf(path) < 0)
            m_items.append({name.isEmpty() ? defaultName(path) : name, NavigationController::normalize(path)});
    }
    settings.endArray();
    emit changed();
}

void BookmarkStore::save(QSettings &settings) const
{
    settings.remove(QStringLiteral("bookmarks"));
    settings.beginWriteArray(QStringLiteral("bookmarks"), int(m_items.size()));
    for (int i = 0; i < m_items.size(); ++i) {
        settings.setArrayIndex(i);
        settings.setValue(QStringLiteral("name"), m_items.at(i).name);
        settings.setValue(QStringLiteral("path"), m_items.at(i).path);
    }
    settings.endArray();
}

} // namespace fm
