#include "navigationcontroller.h"

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using fm::NavigationController;

class TestNavigationController : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;
    QString a, b, c;

private slots:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
        QDir root(m_tmp.path());
        QVERIFY(root.mkpath(QStringLiteral("a/b/c")));
        a = NavigationController::normalize(root.filePath(QStringLiteral("a")));
        b = NavigationController::normalize(root.filePath(QStringLiteral("a/b")));
        c = NavigationController::normalize(root.filePath(QStringLiteral("a/b/c")));
    }

    void navigateRecordsHistory()
    {
        NavigationController nav;
        QSignalSpy changed(&nav, &NavigationController::currentPathChanged);
        QVERIFY(nav.navigateTo(a));
        QVERIFY(nav.navigateTo(b));
        QVERIFY(nav.navigateTo(c));
        QCOMPARE(changed.count(), 3);
        QCOMPARE(nav.currentPath(), c);
        QCOMPARE(nav.backHistory(), QStringList({a, b}));
        QVERIFY(!nav.canGoForward());
    }

    void backAndForward()
    {
        NavigationController nav;
        nav.navigateTo(a);
        nav.navigateTo(b);
        nav.navigateTo(c);
        nav.back();
        QCOMPARE(nav.currentPath(), b);
        nav.back();
        QCOMPARE(nav.currentPath(), a);
        QVERIFY(!nav.canGoBack());
        nav.forward();
        QCOMPARE(nav.currentPath(), b);
        QCOMPARE(nav.forwardHistory(), QStringList({c}));
    }

    void newNavigationClearsForward()
    {
        NavigationController nav;
        nav.navigateTo(a);
        nav.navigateTo(b);
        nav.back();
        QVERIFY(nav.canGoForward());
        nav.navigateTo(c);
        QVERIFY(!nav.canGoForward());
    }

    void upGoesToParent()
    {
        NavigationController nav;
        nav.navigateTo(c);
        nav.up();
        QCOMPARE(nav.currentPath(), b);
        QVERIFY(nav.canGoBack());
    }

    void rootCannotGoUp()
    {
        NavigationController nav;
        nav.navigateTo(QDir::rootPath());
        QVERIFY(!nav.canGoUp());
    }

    void rejectsInvalidPaths()
    {
        NavigationController nav;
        nav.navigateTo(a);
        QVERIFY(!nav.navigateTo(QDir(a).filePath(QStringLiteral("does-not-exist"))));
        QVERIFY(!nav.navigateTo(QString()));
        QCOMPARE(nav.currentPath(), a);
    }

    void samePathIsNoOp()
    {
        NavigationController nav;
        nav.navigateTo(a);
        QSignalSpy changed(&nav, &NavigationController::currentPathChanged);
        QVERIFY(nav.navigateTo(a + QStringLiteral("/")));
        QCOMPARE(changed.count(), 0);
        QVERIFY(!nav.canGoBack());
    }

    void backSkipsDeletedFolders()
    {
        QTemporaryDir tmp;
        QDir(tmp.path()).mkdir(QStringLiteral("gone"));
        const QString gone = NavigationController::normalize(QDir(tmp.path()).filePath(QStringLiteral("gone")));
        NavigationController nav;
        nav.navigateTo(a);
        nav.navigateTo(gone);
        nav.navigateTo(b);
        QVERIFY(QDir(gone).removeRecursively());
        nav.back();
        QCOMPARE(nav.currentPath(), a);
    }

    void recentLocationsAreUniqueAndMostRecentFirst()
    {
        NavigationController nav;
        nav.navigateTo(a);
        nav.navigateTo(b);
        nav.navigateTo(a);
        QCOMPARE(nav.recentLocations(), QStringList({a, b}));
    }

    void historyIsCapped()
    {
        NavigationController nav;
        nav.setMaxHistory(2);
        nav.navigateTo(a);
        nav.navigateTo(b);
        nav.navigateTo(c);
        nav.navigateTo(a);
        QCOMPARE(nav.backHistory(), QStringList({b, c}));
    }
};

QTEST_GUILESS_MAIN(TestNavigationController)
#include "tst_navigationcontroller.moc"
