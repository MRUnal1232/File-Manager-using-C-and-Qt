#include "search/searchindex.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace fm::search;

namespace {
void writeFile(const QString &path, qint64 size)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QByteArray(int(size), 'x'));
}

QStringList names(const QList<SearchResult> &results)
{
    QStringList n;
    for (const auto &r : results)
        n << r.name;
    n.sort();
    return n;
}
} // namespace

class TestSearchIndex : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;
    QString m_root;
    QString m_db;

private slots:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
        m_root = QDir(m_tmp.path()).filePath(QStringLiteral("data"));
        m_db = QDir(m_tmp.path()).filePath(QStringLiteral("index.sqlite"));
        writeFile(m_root + QStringLiteral("/docs/Annual Report.pdf"), 5000);
        writeFile(m_root + QStringLiteral("/docs/report_draft.docx"), 200);
        writeFile(m_root + QStringLiteral("/docs/notes.txt"), 10);
        writeFile(m_root + QStringLiteral("/media/holiday.png"), 3000);
        writeFile(m_root + QStringLiteral("/media/video.mp4"), 9000);
        writeFile(m_root + QStringLiteral("/code/main.cpp"), 100);
        writeFile(m_root + QStringLiteral("/code/100%_done.txt"), 1);
    }

    void indexAndSearch()
    {
        SearchIndex index(m_db);
        QVERIFY2(index.isOpen(), qPrintable(index.lastError()));
        qint64 lastProgress = -1;
        const qint64 n = index.indexTree(m_root, nullptr, [&](qint64 c, const QString &) { lastProgress = c; });
        QCOMPARE(n, qint64(10)); // 7 files + 3 folders
        QCOMPARE(lastProgress, n);
        QCOMPARE(index.roots(), QStringList{QDir::cleanPath(m_root)});

        QCOMPARE(names(index.search(parseQuery(QStringLiteral("report")))),
                 QStringList({QStringLiteral("Annual Report.pdf"), QStringLiteral("report_draft.docx")}));
        QCOMPARE(names(index.search(parseQuery(QStringLiteral("report type:pdf")))),
                 QStringList{QStringLiteral("Annual Report.pdf")});
        QCOMPARE(names(index.search(parseQuery(QStringLiteral("size:>2k")))),
                 QStringList({QStringLiteral("Annual Report.pdf"), QStringLiteral("holiday.png"),
                              QStringLiteral("video.mp4")}));
        QCOMPARE(names(index.search(parseQuery(QStringLiteral("type:image")))),
                 QStringList{QStringLiteral("holiday.png")});
        QCOMPARE(names(index.search(parseQuery(QStringLiteral("type:folder")))),
                 QStringList({QStringLiteral("code"), QStringLiteral("docs"), QStringLiteral("media")}));
        QCOMPARE(names(index.search(parseQuery(QStringLiteral("modified:1d")))).size(), 10);
        QCOMPARE(index.search(parseQuery(QStringLiteral("modified:<2000-01-01"))).size(), 0);
        QCOMPARE(names(index.search(parseQuery(QStringLiteral("in:") + m_root + QStringLiteral("/code")))),
                 QStringList({QStringLiteral("100%_done.txt"), QStringLiteral("main.cpp")}));
        // LIKE wildcards in the query are literal
        QCOMPARE(names(index.search(parseQuery(QStringLiteral("100%")))),
                 QStringList{QStringLiteral("100%_done.txt")});
        QCOMPARE(index.search(parseQuery(QStringLiteral("_")), 100).size(), 2);
    }

    void prefixMatchesRankFirst()
    {
        SearchIndex index(m_db);
        const auto r = index.search(parseQuery(QStringLiteral("report")));
        QCOMPARE(r.first().name, QStringLiteral("report_draft.docx"));
    }

    void refreshDirectoryPicksUpChanges()
    {
        SearchIndex index(m_db);
        writeFile(m_root + QStringLiteral("/docs/new report.pdf"), 1);
        QVERIFY(QFile::remove(m_root + QStringLiteral("/docs/notes.txt")));
        QVERIFY(QDir(m_root + QStringLiteral("/media")).removeRecursively());
        QVERIFY(index.refreshDirectory(m_root + QStringLiteral("/docs")));
        QVERIFY(index.refreshDirectory(m_root));
        QCOMPARE(names(index.search(parseQuery(QStringLiteral("report type:pdf")))),
                 QStringList({QStringLiteral("Annual Report.pdf"), QStringLiteral("new report.pdf")}));
        QVERIFY(index.search(parseQuery(QStringLiteral("notes"))).isEmpty());
        QVERIFY(index.search(parseQuery(QStringLiteral("holiday"))).isEmpty()); // subtree removed

        // A folder moved in from outside gets indexed with its contents.
        writeFile(m_root + QStringLiteral("/moved/inner/deep.txt"), 1);
        QVERIFY(index.refreshDirectory(m_root));
        QCOMPARE(index.search(parseQuery(QStringLiteral("deep"))).size(), 1);
    }

    void reindexSweepsDeletedEntries()
    {
        SearchIndex index(m_db);
        QVERIFY(QFile::remove(m_root + QStringLiteral("/code/main.cpp")));
        index.indexTree(m_root);
        QVERIFY(index.search(parseQuery(QStringLiteral("main"))).isEmpty());
    }

    void cancelLeavesIndexUnchanged()
    {
        SearchIndex index(m_db);
        const qint64 before = index.entryCount();
        std::atomic_bool cancel{true};
        QCOMPARE(index.indexTree(m_root, &cancel), qint64(-1));
        QCOMPARE(index.entryCount(), before);
    }

    void removeRoot()
    {
        SearchIndex index(m_db);
        QVERIFY(index.removeRoot(m_root));
        QCOMPARE(index.entryCount(), qint64(0));
        QVERIFY(index.roots().isEmpty());
    }

    void benchmark10kFiles()
    {
        QTemporaryDir tmp;
        for (int d = 0; d < 100; ++d) {
            const QString dir = QDir(tmp.path()).filePath(QStringLiteral("dir%1").arg(d));
            QDir().mkpath(dir);
            for (int f = 0; f < 100; ++f) {
                QFile file(QDir(dir).filePath(QStringLiteral("file_%1_%2.dat").arg(d).arg(f)));
                QVERIFY(file.open(QIODevice::WriteOnly));
            }
        }
        QTemporaryDir dbDir; // keep the database outside the indexed tree
        SearchIndex index(QDir(dbDir.path()).filePath(QStringLiteral("bench.sqlite")));
        QElapsedTimer t;
        t.start();
        QCOMPARE(index.indexTree(tmp.path()), qint64(10100));
        const qint64 indexMs = t.elapsed();
        t.restart();
        const auto r = index.search(parseQuery(QStringLiteral("file_42_")));
        const qint64 searchMs = t.elapsed();
        QCOMPARE(r.size(), 100);
        qInfo("Indexed 10,100 entries in %lld ms; search took %lld ms", indexMs, searchMs);
        QVERIFY(searchMs < 1000);
    }
};

QTEST_GUILESS_MAIN(TestSearchIndex)
#include "tst_searchindex.moc"
