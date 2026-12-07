#include "duplicates/duplicatefinder.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace fm::duplicates;

namespace {
void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}
} // namespace

class TestDuplicateFinder : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir *m_tmp = nullptr;
    QString p(const QString &rel) const { return QDir(m_tmp->path()).filePath(rel); }

private slots:
    void init() { m_tmp = new QTemporaryDir; }
    void cleanup() { delete m_tmp; }

    void findsGroupsSortedByWaste()
    {
        const QByteArray big(200 * 1024, 'b'); // > partial-hash window
        writeFile(p(QStringLiteral("a/big1.bin")), big);
        writeFile(p(QStringLiteral("b/big2.bin")), big);
        writeFile(p(QStringLiteral("c/big3.bin")), big);
        writeFile(p(QStringLiteral("a/small1.txt")), "same");
        writeFile(p(QStringLiteral("b/small2.txt")), "same");
        writeFile(p(QStringLiteral("unique.txt")), "different");

        Progress last;
        const auto groups = findDuplicates({m_tmp->path()}, {}, nullptr, [&](const Progress &pr) { last = pr; });
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups.at(0).paths.size(), 3);
        QCOMPARE(groups.at(0).wastedBytes(), qint64(big.size()) * 2);
        QCOMPARE(groups.at(1).paths.size(), 2);
        QCOMPARE(last.stage, Progress::Done);
        QCOMPARE(last.filesSeen, qint64(6));
    }

    void sameSizeDifferentContent()
    {
        // Same size and same first 64 KiB, different tail: only the full hash tells them apart.
        QByteArray x(100 * 1024, 'x');
        QByteArray y = x;
        y[y.size() - 1] = 'y';
        writeFile(p(QStringLiteral("x.bin")), x);
        writeFile(p(QStringLiteral("y.bin")), y);
        writeFile(p(QStringLiteral("z.txt")), "abcd");
        writeFile(p(QStringLiteral("w.txt")), "wxyz");
        QVERIFY(findDuplicates({m_tmp->path()}).isEmpty());
    }

    void emptyFilesSkippedByDefault()
    {
        writeFile(p(QStringLiteral("e1")), {});
        writeFile(p(QStringLiteral("e2")), {});
        QVERIFY(findDuplicates({m_tmp->path()}).isEmpty());
        Options o;
        o.minSize = 0;
        QCOMPARE(findDuplicates({m_tmp->path()}, o).size(), 1);
    }

    void overlappingRootsCountOnce()
    {
        writeFile(p(QStringLiteral("d/1.txt")), "dup");
        writeFile(p(QStringLiteral("d/2.txt")), "dup");
        const auto groups = findDuplicates({m_tmp->path(), p(QStringLiteral("d"))});
        QCOMPARE(groups.size(), 1);
        QCOMPARE(groups.first().paths.size(), 2);
    }

    void hardLinkReplacement()
    {
        writeFile(p(QStringLiteral("keep.txt")), "content");
        writeFile(p(QStringLiteral("dupe.txt")), "content");
        QString error;
        QVERIFY2(replaceWithHardLink(p(QStringLiteral("keep.txt")), p(QStringLiteral("dupe.txt")), &error),
                 qPrintable(error));
        QFile f(p(QStringLiteral("dupe.txt")));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("content"));
        // Now they are the same file, so they are no longer reported.
        QVERIFY(findDuplicates({m_tmp->path()}).isEmpty());
    }

    void cancel()
    {
        writeFile(p(QStringLiteral("1")), "x");
        writeFile(p(QStringLiteral("2")), "x");
        std::atomic_bool stop{true};
        QVERIFY(findDuplicates({m_tmp->path()}, {}, &stop).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestDuplicateFinder)
#include "tst_duplicatefinder.moc"
