#include "organizer/organizerservice.h"
#include "organizer/rule.h"
#include "services/fileopsservice.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace fm::organizer;

class TestOrganizer : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir *m_tmp = nullptr;
    QString p(const QString &rel) const { return QDir(m_tmp->path()).filePath(rel); }
    void make(const QString &rel, int ageDays = 0, int size = 10)
    {
        QDir().mkpath(QFileInfo(p(rel)).absolutePath());
        QFile f(p(rel));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(size, 'x'));
        f.flush();
        QVERIFY(f.setFileTime(QDateTime::currentDateTime().addDays(-ageDays), QFileDevice::FileModificationTime));
    }
    Rule pdfRule() const
    {
        Rule r;
        r.id = Rule::newId();
        r.sourceDir = p(QStringLiteral("Downloads"));
        r.patterns = {QStringLiteral("*.pdf")};
        r.olderThanDays = 3;
        r.action = Action::Move;
        r.targetDir = p(QStringLiteral("Documents/PDFs"));
        return r;
    }

private slots:
    void init() { m_tmp = new QTemporaryDir; }
    void cleanup() { delete m_tmp; }

    void reportExampleRule()
    {
        make(QStringLiteral("Downloads/old.pdf"), 5);
        make(QStringLiteral("Downloads/OLD2.PDF"), 4);
        make(QStringLiteral("Downloads/new.pdf"), 1);
        make(QStringLiteral("Downloads/old.docx"), 10);
        make(QStringLiteral("Downloads/sub/deep.pdf"), 10);
        const Rule rule = pdfRule();
        QVERIFY(rule.validate().isEmpty());
        QCOMPARE(rule.summary(), QStringLiteral("Move *.pdf from Downloads to %1 after 3 days")
                                     .arg(QDir::toNativeSeparators(p(QStringLiteral("Documents/PDFs")))));
        auto actions = plan({rule});
        QStringList names;
        for (const auto &a : actions)
            names << QFileInfo(a.source).fileName();
        names.sort();
        QCOMPARE(names, QStringList({QStringLiteral("OLD2.PDF"), QStringLiteral("old.pdf")}));
        QCOMPARE(actions.first().targetDir, QDir::cleanPath(p(QStringLiteral("Documents/PDFs"))));

        Rule withSub = rule;
        withSub.includeSubfolders = true;
        QCOMPARE(plan({withSub}).size(), 3);
    }

    void firstMatchingRuleWins()
    {
        make(QStringLiteral("Downloads/a.pdf"), 10);
        Rule first = pdfRule();
        Rule second = pdfRule();
        second.id = Rule::newId();
        second.action = Action::Trash;
        const auto actions = plan({first, second});
        QCOMPARE(actions.size(), 1);
        QCOMPARE(actions.first().ruleId, first.id);
        first.enabled = false;
        QVERIFY(plan({first, second}).first().action == Action::Trash);
    }

    void tokensAndRelativeTargets()
    {
        make(QStringLiteral("Downloads/pic.JPG"), 0);
        make(QStringLiteral("Downloads/song.mp3"), 0);
        make(QStringLiteral("Downloads/thing.xyz"), 0);
        Rule r;
        r.id = Rule::newId();
        r.sourceDir = p(QStringLiteral("Downloads"));
        r.targetDir = QStringLiteral("{type}");
        QMap<QString, QString> targets;
        for (const auto &a : plan({r}))
            targets[QFileInfo(a.source).fileName()] = QDir(a.targetDir).dirName();
        QCOMPARE(targets.value(QStringLiteral("pic.JPG")), QStringLiteral("Images"));
        QCOMPARE(targets.value(QStringLiteral("song.mp3")), QStringLiteral("Audio"));
        QCOMPARE(targets.value(QStringLiteral("thing.xyz")), QStringLiteral("Other"));

        // Files already sorted into their target folder are left alone.
        r.includeSubfolders = true;
        make(QStringLiteral("Downloads/Images/already.png"), 0);
        for (const auto &a : plan({r}))
            QVERIFY(QFileInfo(a.source).fileName() != QLatin1String("already.png"));

        r.targetDir = QStringLiteral("{year}/{month}");
        const auto a = plan({r}).first();
        QVERIFY(a.targetDir.contains(QString::number(QDate::currentDate().year())));
    }

    void validation()
    {
        Rule r;
        QVERIFY(!r.validate().isEmpty());
        r.sourceDir = m_tmp->path();
        QVERIFY(r.validate().contains(QStringLiteral("target")));
        r.action = Action::Trash;
        QVERIFY(r.validate().isEmpty());
        r.patterns = {QStringLiteral("  ")};
        QVERIFY(!r.validate().isEmpty());
    }

    void jsonRoundTrip()
    {
        const QString file = p(QStringLiteral("rules.json"));
        Rule r = pdfRule();
        r.name = QStringLiteral("Old PDFs");
        r.minSize = 1234;
        Settings s;
        s.autoRun = true;
        s.intervalMinutes = 15;
        QVERIFY(saveRules(file, {r}, s));
        QList<Rule> loaded;
        Settings ls;
        QVERIFY(loadRules(file, &loaded, &ls));
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().id, r.id);
        QCOMPARE(loaded.first().name, r.name);
        QCOMPARE(loaded.first().patterns, r.patterns);
        QCOMPARE(loaded.first().olderThanDays, 3);
        QCOMPARE(loaded.first().minSize, qint64(1234));
        QCOMPARE(loaded.first().targetDir, r.targetDir);
        QVERIFY(ls.autoRun);
        QCOMPARE(ls.intervalMinutes, 15);
    }

    void applyRunsThroughQueueAndUndo()
    {
        make(QStringLiteral("Downloads/a.pdf"), 10);
        make(QStringLiteral("Downloads/b.pdf"), 10);
        fm::FileOpsService ops;
        OrganizerService svc(&ops, p(QStringLiteral("cfg/rules.json")));
        svc.setRules({pdfRule()});
        QVERIFY(QFile::exists(p(QStringLiteral("cfg/rules.json"))));

        QSignalSpy finished(&svc, &OrganizerService::runFinished);
        svc.runNow();
        QVERIFY(finished.wait(5000));
        QCOMPARE(finished.first().at(0).toInt(), 2);
        QTRY_VERIFY(ops.isIdle());
        QTRY_VERIFY(QFile::exists(p(QStringLiteral("Documents/PDFs/a.pdf"))));
        QVERIFY(QFile::exists(p(QStringLiteral("Documents/PDFs/b.pdf"))));
        QVERIFY(!QFile::exists(p(QStringLiteral("Downloads/a.pdf"))));

        QTRY_VERIFY(ops.canUndo());
        const auto id = ops.undo();
        QTRY_VERIFY(ops.info(id).isFinished());
        QVERIFY(QFile::exists(p(QStringLiteral("Downloads/a.pdf"))));
        QVERIFY(QFile::exists(p(QStringLiteral("Downloads/b.pdf"))));
    }
};

QTEST_GUILESS_MAIN(TestOrganizer)
#include "tst_organizer.moc"
