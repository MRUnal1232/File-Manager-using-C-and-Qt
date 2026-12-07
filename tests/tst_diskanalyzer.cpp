#include "diskusage/diskanalyzer.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace fm::diskusage;

class TestDiskAnalyzer : public QObject
{
    Q_OBJECT

private slots:
    void sizesRollUp()
    {
        QTemporaryDir tmp;
        auto write = [&](const QString &rel, int size) {
            const QString path = QDir(tmp.path()).filePath(rel);
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray(size, 'a'));
        };
        write(QStringLiteral("small.txt"), 10);
        write(QStringLiteral("big/a.bin"), 1000);
        write(QStringLiteral("big/sub/b.bin"), 500);
        write(QStringLiteral("mid/c.bin"), 300);

        const auto root = analyze(tmp.path());
        QVERIFY(root);
        QCOMPARE(root->size, qint64(1810));
        QCOMPARE(root->fileCount, qint64(4));
        QCOMPARE(int(root->children.size()), 3);
        QCOMPARE(root->children.at(0)->name, QStringLiteral("big")); // largest first
        QCOMPARE(root->children.at(0)->size, qint64(1500));
        QCOMPARE(root->children.at(0)->parent, root.get());
        QCOMPARE(root->children.at(2)->name, QStringLiteral("small.txt"));
    }

    void cancelReturnsNull()
    {
        QTemporaryDir tmp;
        QFile f(QDir(tmp.path()).filePath(QStringLiteral("x")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        std::atomic_bool stop{true};
        QVERIFY(!analyze(tmp.path(), &stop));
    }

    void squarifyTilesExactly()
    {
        const QRectF bounds(0, 0, 600, 400);
        const QList<qint64> sizes{6, 6, 4, 3, 2, 2, 1};
        const QList<QRectF> rects = squarify(sizes, bounds);
        QCOMPARE(rects.size(), sizes.size());
        double total = 0;
        for (int i = 0; i < rects.size(); ++i) {
            const QRectF &r = rects.at(i);
            QVERIFY(bounds.adjusted(-0.001, -0.001, 0.001, 0.001).contains(r));
            // area proportional to size (total size 24 over 240000 px)
            QVERIFY(qAbs(r.width() * r.height() - sizes.at(i) * 10000.0) < 1.0);
            total += r.width() * r.height();
            for (int j = i + 1; j < rects.size(); ++j)
                QVERIFY(r.intersected(rects.at(j)).width() * r.intersected(rects.at(j)).height() < 0.01);
        }
        QVERIFY(qAbs(total - 240000.0) < 1.0);
    }

    void squarifyIgnoresZeroSizes()
    {
        const QList<QRectF> rects = squarify({10, 0, 5}, QRectF(0, 0, 30, 10));
        QVERIFY(rects.at(1).isNull());
        QVERIFY(!rects.at(0).isEmpty());
        QVERIFY(!rects.at(2).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestDiskAnalyzer)
#include "tst_diskanalyzer.moc"
