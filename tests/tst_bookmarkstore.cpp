#include "bookmarkstore.h"
#include "navigationcontroller.h"

#include <QDir>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using fm::BookmarkStore;
using fm::NavigationController;

class TestBookmarkStore : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;
    QString dir(const QString &name) const
    {
        QDir(m_tmp.path()).mkpath(name);
        return NavigationController::normalize(QDir(m_tmp.path()).filePath(name));
    }

private slots:
    void addRemoveRename()
    {
        BookmarkStore store;
        QSignalSpy changed(&store, &BookmarkStore::changed);
        const QString docs = dir(QStringLiteral("Docs"));
        QVERIFY(store.add(docs));
        QCOMPARE(store.bookmarks().size(), 1);
        QCOMPARE(store.bookmarks().first().name, QStringLiteral("Docs"));
        QVERIFY(!store.add(docs + QStringLiteral("/"))); // duplicate after normalising
        QVERIFY(store.contains(docs));
        QVERIFY(store.rename(docs, QStringLiteral("  My docs ")));
        QCOMPARE(store.bookmarks().first().name, QStringLiteral("My docs"));
        QVERIFY(!store.rename(docs, QStringLiteral("   ")));
        QVERIFY(store.remove(docs));
        QVERIFY(!store.remove(docs));
        QCOMPARE(changed.count(), 3);
    }

    void rejectsFilesAndMissingPaths()
    {
        BookmarkStore store;
        QFile f(QDir(m_tmp.path()).filePath(QStringLiteral("file.txt")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        QVERIFY(!store.add(f.fileName()));
        QVERIFY(!store.add(QDir(m_tmp.path()).filePath(QStringLiteral("missing"))));
        QVERIFY(!store.add(QString()));
    }

    void moveReorders()
    {
        BookmarkStore store;
        store.add(dir(QStringLiteral("a")));
        store.add(dir(QStringLiteral("b")));
        store.add(dir(QStringLiteral("c")));
        QVERIFY(store.move(2, 0));
        QCOMPARE(store.bookmarks().at(0).name, QStringLiteral("c"));
        QCOMPARE(store.bookmarks().at(1).name, QStringLiteral("a"));
        QVERIFY(!store.move(0, 5));
    }

    void saveAndLoad()
    {
        const QString ini = QDir(m_tmp.path()).filePath(QStringLiteral("settings.ini"));
        {
            BookmarkStore store;
            store.add(dir(QStringLiteral("x")), QStringLiteral("Ex"));
            store.add(dir(QStringLiteral("y")));
            QSettings s(ini, QSettings::IniFormat);
            store.save(s);
        }
        BookmarkStore loaded;
        QSettings s(ini, QSettings::IniFormat);
        loaded.load(s);
        QCOMPARE(loaded.bookmarks().size(), 2);
        QCOMPARE(loaded.bookmarks().at(0).name, QStringLiteral("Ex"));
        QCOMPARE(loaded.bookmarks().at(1).path, dir(QStringLiteral("y")));
    }
};

QTEST_GUILESS_MAIN(TestBookmarkStore)
#include "tst_bookmarkstore.moc"
