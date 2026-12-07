#include "rename/batchrename.h"
#include "services/fileopsservice.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace fm::rename;

class TestBatchRename : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir *m_tmp = nullptr;
    QString p(const QString &name) const { return QDir(m_tmp->path()).filePath(name); }
    QStringList make(const QStringList &names)
    {
        QStringList paths;
        for (const QString &n : names) {
            QFile f(p(n));
            f.open(QIODevice::WriteOnly);
            f.write(n.toUtf8());
            paths << p(n);
        }
        return paths;
    }
    static QStringList newNames(const QList<Preview> &previews)
    {
        QStringList n;
        for (const auto &x : previews)
            n << x.newName;
        return n;
    }

private slots:
    void init() { m_tmp = new QTemporaryDir; }
    void cleanup() { delete m_tmp; }

    void plainFindReplace()
    {
        const auto paths = make({QStringLiteral("IMG_001.jpg"), QStringLiteral("img_002.JPG")});
        Options o;
        o.find = QStringLiteral("img_");
        o.replace = QStringLiteral("Holiday ");
        QCOMPARE(newNames(computeRenames(paths, o)),
                 QStringList({QStringLiteral("Holiday 001.jpg"), QStringLiteral("Holiday 002.JPG")}));
        o.caseSensitive = true;
        QCOMPARE(newNames(computeRenames(paths, o)),
                 QStringList({QStringLiteral("IMG_001.jpg"), QStringLiteral("Holiday 002.JPG")}));
    }

    void regexWithGroups()
    {
        const auto paths = make({QStringLiteral("2026-12-07 report.txt")});
        Options o;
        o.regex = true;
        o.find = QStringLiteral("^(\\d{4})-(\\d{2})-(\\d{2}) (.*)$");
        o.replace = QStringLiteral("\\4 \\3.\\2.\\1");
        QCOMPARE(computeRenames(paths, o).first().newName, QStringLiteral("report 07.12.2026.txt"));
    }

    void invalidRegexIsReported()
    {
        const auto paths = make({QStringLiteral("a.txt")});
        Options o;
        o.regex = true;
        o.find = QStringLiteral("(unclosed");
        const auto r = computeRenames(paths, o);
        QVERIFY(r.first().error.contains(QStringLiteral("regular expression")));
        QVERIFY(hasErrors(r));
    }

    void numberingTemplate()
    {
        const auto paths = make({QStringLiteral("b.png"), QStringLiteral("a.png"), QStringLiteral("c.png")});
        Options o;
        o.pattern = QStringLiteral("Photo {n:3}");
        o.start = 9;
        o.step = 1;
        QCOMPARE(newNames(computeRenames(paths, o)),
                 QStringList({QStringLiteral("Photo 009.png"), QStringLiteral("Photo 010.png"),
                              QStringLiteral("Photo 011.png")}));
        o.pattern = QStringLiteral("{parent}_{name}_{n}.{ext}");
        o.keepExtension = false;
        o.start = 1;
        const QString parent = QDir(m_tmp->path()).dirName();
        QCOMPARE(computeRenames(paths, o).first().newName, parent + QStringLiteral("_b.png_1.png"));
    }

    void caseChanges()
    {
        const auto paths = make({QStringLiteral("my holiday-photo.JPG")});
        Options o;
        o.caseChange = CaseChange::Title;
        QCOMPARE(computeRenames(paths, o).first().newName, QStringLiteral("My Holiday-Photo.JPG"));
        o.caseChange = CaseChange::Upper;
        QCOMPARE(computeRenames(paths, o).first().newName, QStringLiteral("MY HOLIDAY-PHOTO.JPG"));
    }

    void detectsClashes()
    {
        const auto paths = make({QStringLiteral("a1.txt"), QStringLiteral("a2.txt")});
        make({QStringLiteral("outside.txt")});
        Options o;
        o.pattern = QStringLiteral("same");
        auto r = computeRenames(paths, o);
        QVERIFY(r.at(0).error.isEmpty());
        QVERIFY(r.at(1).error.contains(QStringLiteral("Same new name")));

        o.pattern = QStringLiteral("outside");
        r = computeRenames({paths.first()}, o);
        QVERIFY(r.first().error.contains(QStringLiteral("already exists")));

        o.pattern = QStringLiteral("bad/name");
        QVERIFY(!computeRenames({paths.first()}, o).first().error.isEmpty());
    }

    void swapIsAllowedAndUndoable()
    {
        const auto paths = make({QStringLiteral("a.txt"), QStringLiteral("b.txt")});
        // a -> b, b -> a: both targets are in the batch, so no clash.
        fm::FileOpsService svc;
        QString error;
        QVERIFY2(svc.renameBatch({{paths.at(0), QStringLiteral("b.txt")}, {paths.at(1), QStringLiteral("a.txt")}}, &error),
                 qPrintable(error));
        auto read = [this](const QString &n) {
            QFile f(p(n));
            f.open(QIODevice::ReadOnly);
            return QString::fromUtf8(f.readAll());
        };
        QCOMPARE(read(QStringLiteral("a.txt")), QStringLiteral("b.txt"));
        QCOMPARE(read(QStringLiteral("b.txt")), QStringLiteral("a.txt"));
        QCOMPARE(QDir(m_tmp->path()).entryList(QDir::Files | QDir::Hidden).size(), 2); // no temp files left

        QVERIFY(svc.canUndo());
        const auto id = svc.undo();
        QTRY_VERIFY(svc.info(id).isFinished());
        QCOMPARE(fm::toString(svc.info(id).state), fm::toString(fm::OperationState::Completed));
        QCOMPARE(read(QStringLiteral("a.txt")), QStringLiteral("a.txt"));
        QCOMPARE(read(QStringLiteral("b.txt")), QStringLiteral("b.txt"));
    }

    void batchFailureRollsBack()
    {
        const auto paths = make({QStringLiteral("x.txt"), QStringLiteral("y.txt")});
        make({QStringLiteral("taken.txt")});
        fm::FileOpsService svc;
        QString error;
        QVERIFY(!svc.renameBatch({{paths.at(0), QStringLiteral("x2.txt")}, {paths.at(1), QStringLiteral("taken.txt")}},
                                 &error));
        QVERIFY(QFile::exists(p(QStringLiteral("x.txt"))));
        QVERIFY(QFile::exists(p(QStringLiteral("y.txt"))));
        QVERIFY(!QFile::exists(p(QStringLiteral("x2.txt"))));
        QVERIFY(!svc.canUndo());
    }
};

QTEST_GUILESS_MAIN(TestBatchRename)
#include "tst_batchrename.moc"
