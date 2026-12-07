#include "search/searchquery.h"

#include <QtTest>

using namespace fm::search;

class TestSearchQuery : public QObject
{
    Q_OBJECT

private slots:
    void sizes()
    {
        QCOMPARE(parseSize(QStringLiteral("100")), qint64(100));
        QCOMPARE(parseSize(QStringLiteral("1k")), qint64(1024));
        QCOMPARE(parseSize(QStringLiteral("100MB")), qint64(100) * 1024 * 1024);
        QCOMPARE(parseSize(QStringLiteral("1.5 GiB")), qint64(1.5 * 1024 * 1024 * 1024));
        QCOMPARE(parseSize(QStringLiteral("abc")), qint64(-1));
    }

    void reportExample()
    {
        const QDateTime now(QDate(2026, 12, 7), QTime(12, 0));
        const SearchQuery q = parseQuery(QStringLiteral("report size:>100MB type:pdf modified:7d"), now);
        QCOMPARE(q.terms, QStringList{QStringLiteral("report")});
        QCOMPARE(q.minSize, qint64(100) * 1024 * 1024);
        QCOMPARE(q.maxSize, qint64(-1));
        QCOMPARE(q.extensions, QStringList{QStringLiteral("pdf")});
        QCOMPARE(q.modifiedAfter, now.addDays(-7));
        QVERIFY(q.errors.isEmpty());
    }

    void categoriesAndFolders()
    {
        SearchQuery q = parseQuery(QStringLiteral("type:image"));
        QVERIFY(q.extensions.contains(QStringLiteral("png")));
        QVERIFY(q.extensions.contains(QStringLiteral("jpg")));
        q = parseQuery(QStringLiteral("type:folder src"));
        QVERIFY(q.foldersOnly);
        q = parseQuery(QStringLiteral("ext:.CPP,h"));
        QCOMPARE(q.extensions, QStringList({QStringLiteral("cpp"), QStringLiteral("h")}));
    }

    void rangesAndDates()
    {
        SearchQuery q = parseQuery(QStringLiteral("size:1MB..2MB modified:>2026-01-31"));
        QCOMPARE(q.minSize, qint64(1024 * 1024));
        QCOMPARE(q.maxSize, qint64(2 * 1024 * 1024));
        QCOMPARE(q.modifiedAfter, QDate(2026, 1, 31).startOfDay());
        q = parseQuery(QStringLiteral("size:<10k modified:<2026-06-01"));
        QCOMPARE(q.maxSize, qint64(10240));
        QCOMPARE(q.modifiedBefore, QDate(2026, 6, 1).startOfDay());
    }

    void quotedPhraseAndBadFilters()
    {
        SearchQuery q = parseQuery(QStringLiteral("\"annual report\" size:>huge modified:soon"));
        QCOMPARE(q.terms, QStringList{QStringLiteral("annual report")});
        QCOMPARE(q.errors.size(), 2);
    }

    void windowsPathIsATerm()
    {
        const SearchQuery q = parseQuery(QStringLiteral("C:notes"));
        QCOMPARE(q.terms.size(), 1);
    }

    void emptyQuery()
    {
        QVERIFY(parseQuery(QStringLiteral("   ")).isEmpty());
        QVERIFY(!parseQuery(QStringLiteral("x")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestSearchQuery)
#include "tst_searchquery.moc"
