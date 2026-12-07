#include "services/fileopsservice.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace fm;

// Compare states via their names so failures print readably.
#define QCOMPARE_STATE(actual, expected) QCOMPARE(fm::toString(actual), fm::toString(expected))

namespace {

void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(data), qint64(data.size()));
}

QByteArray readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

bool waitFinished(FileOpsService &svc, OperationId id, int timeoutMs = 20000)
{
    QElapsedTimer t;
    t.start();
    while (!svc.info(id).isFinished() && t.elapsed() < timeoutMs)
        QTest::qWait(10);
    // Let the queued finished-notification (undo bookkeeping) run on this thread.
    QTest::qWait(30);
    return svc.info(id).isFinished();
}

bool waitState(FileOpsService &svc, OperationId id, OperationState state, int timeoutMs = 10000)
{
    QElapsedTimer t;
    t.start();
    while (svc.info(id).state != state && t.elapsed() < timeoutMs)
        QTest::qWait(5);
    return svc.info(id).state == state;
}

bool trashWorks()
{
    static int cached = -1;
    if (cached < 0) {
        QTemporaryDir tmp;
        const QString probe = QDir(tmp.path()).filePath(QStringLiteral("probe.txt"));
        QFile f(probe);
        cached = f.open(QIODevice::WriteOnly) && (f.close(), QFile::moveToTrash(probe)) ? 1 : 0;
    }
    return cached == 1;
}

} // namespace

class TestFileOpsService : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir *m_tmp = nullptr;
    QString path(const QString &rel) const { return QDir(m_tmp->path()).filePath(rel); }

private slots:
    void init()
    {
        m_tmp = new QTemporaryDir;
        QVERIFY(m_tmp->isValid());
    }
    void cleanup()
    {
        delete m_tmp;
        m_tmp = nullptr;
    }

    void uniqueName()
    {
        writeFile(path(QStringLiteral("a.txt")), "x");
        writeFile(path(QStringLiteral("a (1).txt")), "x");
        writeFile(path(QStringLiteral("arc.tar.gz")), "x");
        QDir().mkdir(path(QStringLiteral("dir.v2")));
        QCOMPARE(FileOpsService::uniqueName(m_tmp->path(), QStringLiteral("b.txt")), path(QStringLiteral("b.txt")));
        QCOMPARE(FileOpsService::uniqueName(m_tmp->path(), QStringLiteral("a.txt")), path(QStringLiteral("a (2).txt")));
        QCOMPARE(FileOpsService::uniqueName(m_tmp->path(), QStringLiteral("arc.tar.gz")), path(QStringLiteral("arc (1).tar.gz")));
        QCOMPARE(FileOpsService::uniqueName(m_tmp->path(), QStringLiteral("dir.v2")), path(QStringLiteral("dir.v2 (1)")));
    }

    void copyFilesAndFolders()
    {
        writeFile(path(QStringLiteral("src/one.txt")), "hello");
        writeFile(path(QStringLiteral("src/tree/two.bin")), QByteArray(300000, 'z'));
        writeFile(path(QStringLiteral("src/tree/deep/three.txt")), "three");
        QDir().mkpath(path(QStringLiteral("dst")));

        FileOpsService svc;
        QSignalSpy finished(&svc, &FileOpsService::operationFinished);
        const OperationId id = svc.copy({path(QStringLiteral("src/one.txt")), path(QStringLiteral("src/tree"))},
                                        path(QStringLiteral("dst")));
        QVERIFY(id != 0);
        QVERIFY(waitFinished(svc, id));
        const OperationInfo info = svc.info(id);
        QCOMPARE_STATE(info.state, OperationState::Completed);
        QCOMPARE(info.bytesTotal, qint64(5 + 300000 + 5));
        QCOMPARE(info.bytesDone, info.bytesTotal);
        QCOMPARE(info.itemsDone, 2);
        QCOMPARE(finished.count(), 1);

        QCOMPARE(readFile(path(QStringLiteral("dst/one.txt"))), QByteArray("hello"));
        QCOMPARE(readFile(path(QStringLiteral("dst/tree/two.bin"))), QByteArray(300000, 'z'));
        QCOMPARE(readFile(path(QStringLiteral("dst/tree/deep/three.txt"))), QByteArray("three"));
        QVERIFY(QFile::exists(path(QStringLiteral("src/one.txt")))); // source untouched
        QVERIFY(svc.canUndo());
    }

    void copyIntoSameFolderAutoRenames()
    {
        writeFile(path(QStringLiteral("a.txt")), "a");
        FileOpsService svc;
        // Overwrite must never clobber the source with itself.
        const OperationId id = svc.copy({path(QStringLiteral("a.txt"))}, m_tmp->path(), ConflictPolicy::Overwrite);
        QVERIFY(waitFinished(svc, id));
        QCOMPARE_STATE(svc.info(id).state, OperationState::Completed);
        QCOMPARE(readFile(path(QStringLiteral("a.txt"))), QByteArray("a"));
        QCOMPARE(readFile(path(QStringLiteral("a (1).txt"))), QByteArray("a"));
    }

    void conflictPolicies()
    {
        writeFile(path(QStringLiteral("src/f.txt")), "new");
        writeFile(path(QStringLiteral("dst/f.txt")), "old");
        FileOpsService svc;

        OperationId id = svc.copy({path(QStringLiteral("src/f.txt"))}, path(QStringLiteral("dst")), ConflictPolicy::Skip);
        QVERIFY(waitFinished(svc, id));
        QCOMPARE(readFile(path(QStringLiteral("dst/f.txt"))), QByteArray("old"));
        QVERIFY(!QFile::exists(path(QStringLiteral("dst/f (1).txt"))));

        id = svc.copy({path(QStringLiteral("src/f.txt"))}, path(QStringLiteral("dst")), ConflictPolicy::AutoRename);
        QVERIFY(waitFinished(svc, id));
        QCOMPARE(readFile(path(QStringLiteral("dst/f (1).txt"))), QByteArray("new"));

        id = svc.copy({path(QStringLiteral("src/f.txt"))}, path(QStringLiteral("dst")), ConflictPolicy::Overwrite);
        QVERIFY(waitFinished(svc, id));
        QCOMPARE(readFile(path(QStringLiteral("dst/f.txt"))), QByteArray("new"));
    }

    void copyFolderIntoItselfFails()
    {
        writeFile(path(QStringLiteral("dir/x.txt")), "x");
        QDir().mkpath(path(QStringLiteral("dir/sub")));
        FileOpsService svc;
        const OperationId id = svc.copy({path(QStringLiteral("dir"))}, path(QStringLiteral("dir/sub")));
        QVERIFY(waitFinished(svc, id));
        const OperationInfo info = svc.info(id);
        QCOMPARE_STATE(info.state, OperationState::Failed);
        QCOMPARE(info.errors.size(), 1);
        QVERIFY(!QFile::exists(path(QStringLiteral("dir/sub/dir"))));
    }

    void missingSourceIsReportedPerItem()
    {
        writeFile(path(QStringLiteral("ok.txt")), "ok");
        QDir().mkpath(path(QStringLiteral("dst")));
        FileOpsService svc;
        const OperationId id = svc.copy({path(QStringLiteral("missing.txt")), path(QStringLiteral("ok.txt"))},
                                        path(QStringLiteral("dst")));
        QVERIFY(waitFinished(svc, id));
        const OperationInfo info = svc.info(id);
        QCOMPARE_STATE(info.state, OperationState::CompletedWithErrors);
        QCOMPARE(info.errors.size(), 1);
        QVERIFY(QFile::exists(path(QStringLiteral("dst/ok.txt"))));
    }

    void moveAndUndo()
    {
        writeFile(path(QStringLiteral("src/m.txt")), "move me");
        writeFile(path(QStringLiteral("src/folder/inner.txt")), "inner");
        QDir().mkpath(path(QStringLiteral("dst")));
        FileOpsService svc;
        QSignalSpy undoSpy(&svc, &FileOpsService::undoAvailableChanged);

        const OperationId id = svc.move({path(QStringLiteral("src/m.txt")), path(QStringLiteral("src/folder"))},
                                        path(QStringLiteral("dst")));
        QVERIFY(waitFinished(svc, id));
        QCOMPARE_STATE(svc.info(id).state, OperationState::Completed);
        QVERIFY(!QFile::exists(path(QStringLiteral("src/m.txt"))));
        QCOMPARE(readFile(path(QStringLiteral("dst/m.txt"))), QByteArray("move me"));
        QCOMPARE(readFile(path(QStringLiteral("dst/folder/inner.txt"))), QByteArray("inner"));
        QVERIFY(svc.canUndo());
        QVERIFY(svc.undoLabel().startsWith(QStringLiteral("Move")));

        const OperationId undoId = svc.undo();
        QVERIFY(undoId != 0);
        QVERIFY(waitFinished(svc, undoId));
        QCOMPARE_STATE(svc.info(undoId).state, OperationState::Completed);
        QCOMPARE(readFile(path(QStringLiteral("src/m.txt"))), QByteArray("move me"));
        QCOMPARE(readFile(path(QStringLiteral("src/folder/inner.txt"))), QByteArray("inner"));
        QVERIFY(!QFile::exists(path(QStringLiteral("dst/m.txt"))));
        QVERIFY(!svc.canUndo());
    }

    void moveOntoItselfIsNoOp()
    {
        writeFile(path(QStringLiteral("same.txt")), "s");
        FileOpsService svc;
        const OperationId id = svc.move({path(QStringLiteral("same.txt"))}, m_tmp->path());
        QVERIFY(waitFinished(svc, id));
        QCOMPARE_STATE(svc.info(id).state, OperationState::Completed);
        QCOMPARE(readFile(path(QStringLiteral("same.txt"))), QByteArray("s"));
        QVERIFY(!QFile::exists(path(QStringLiteral("same (1).txt"))));
    }

    void renameAndUndo()
    {
        writeFile(path(QStringLiteral("old.txt")), "r");
        writeFile(path(QStringLiteral("taken.txt")), "t");
        FileOpsService svc;
        QString error;
        QVERIFY(!svc.rename(path(QStringLiteral("old.txt")), QStringLiteral("taken.txt"), &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!svc.rename(path(QStringLiteral("old.txt")), QStringLiteral("a/b"), &error));
        QVERIFY(svc.rename(path(QStringLiteral("old.txt")), QStringLiteral("new.txt"), &error));
        QVERIFY(QFile::exists(path(QStringLiteral("new.txt"))));
        QVERIFY(svc.canUndo());
        const OperationId id = svc.undo();
        QVERIFY(waitFinished(svc, id));
        QVERIFY(QFile::exists(path(QStringLiteral("old.txt"))));
        QVERIFY(!QFile::exists(path(QStringLiteral("new.txt"))));
    }

    void trashAndUndo()
    {
        if (!trashWorks())
            QSKIP("No usable Trash in this environment");
        writeFile(path(QStringLiteral("t/bye.txt")), "bye");
        FileOpsService svc;
        const OperationId id = svc.moveToTrash({path(QStringLiteral("t/bye.txt"))});
        QVERIFY(waitFinished(svc, id));
        QCOMPARE_STATE(svc.info(id).state, OperationState::Completed);
        QVERIFY(!QFile::exists(path(QStringLiteral("t/bye.txt"))));

        const OperationId undoId = svc.undo();
        QVERIFY(waitFinished(svc, undoId));
        QCOMPARE_STATE(svc.info(undoId).state, OperationState::Completed);
        QCOMPARE(readFile(path(QStringLiteral("t/bye.txt"))), QByteArray("bye"));
    }

    void createFolderAndUndo()
    {
        if (!trashWorks())
            QSKIP("No usable Trash in this environment");
        FileOpsService svc;
        QString created;
        QVERIFY(svc.createFolder(m_tmp->path(), QStringLiteral("New Folder"), &created));
        QCOMPARE(created, path(QStringLiteral("New Folder")));
        QString second;
        QVERIFY(svc.createFolder(m_tmp->path(), QStringLiteral("New Folder"), &second));
        QCOMPARE(second, path(QStringLiteral("New Folder (1)")));
        const OperationId id = svc.undo();
        QVERIFY(waitFinished(svc, id));
        QVERIFY(!QFileInfo::exists(second));
        QVERIFY(QFileInfo::exists(created));
    }

    void undoCopyRemovesCopies()
    {
        if (!trashWorks())
            QSKIP("No usable Trash in this environment");
        writeFile(path(QStringLiteral("src/c.txt")), "c");
        QDir().mkpath(path(QStringLiteral("dst")));
        FileOpsService svc;
        const OperationId id = svc.copy({path(QStringLiteral("src/c.txt"))}, path(QStringLiteral("dst")));
        QVERIFY(waitFinished(svc, id));
        QVERIFY(QFile::exists(path(QStringLiteral("dst/c.txt"))));
        const OperationId undoId = svc.undo();
        QVERIFY(waitFinished(svc, undoId));
        QVERIFY(!QFile::exists(path(QStringLiteral("dst/c.txt"))));
        QVERIFY(QFile::exists(path(QStringLiteral("src/c.txt"))));
    }

    void deletePermanently()
    {
        writeFile(path(QStringLiteral("d/file.txt")), "d");
        writeFile(path(QStringLiteral("single.txt")), "s");
        FileOpsService svc;
        const OperationId id = svc.deletePermanently({path(QStringLiteral("d")), path(QStringLiteral("single.txt"))});
        QVERIFY(waitFinished(svc, id));
        QCOMPARE_STATE(svc.info(id).state, OperationState::Completed);
        QVERIFY(!QFileInfo::exists(path(QStringLiteral("d"))));
        QVERIFY(!QFileInfo::exists(path(QStringLiteral("single.txt"))));
        QVERIFY(!svc.canUndo());
    }

    void pauseResume()
    {
        const QByteArray big(64 * 1024 * 1024, 'p');
        writeFile(path(QStringLiteral("big.bin")), big);
        QDir().mkpath(path(QStringLiteral("dst")));
        FileOpsService svc;
        const OperationId id = svc.copy({path(QStringLiteral("big.bin"))}, path(QStringLiteral("dst")));
        svc.pause(id);
        QVERIFY(waitState(svc, id, OperationState::Paused));
        const qint64 done = svc.info(id).bytesDone;
        QVERIFY(done < big.size());
        QTest::qWait(100);
        QCOMPARE(svc.info(id).bytesDone, done); // no progress while paused

        svc.resume(id);
        QVERIFY(waitFinished(svc, id));
        QCOMPARE_STATE(svc.info(id).state, OperationState::Completed);
        QCOMPARE(QFileInfo(path(QStringLiteral("dst/big.bin"))).size(), qint64(big.size()));
    }

    void cancelRemovesPartialFile()
    {
        writeFile(path(QStringLiteral("big.bin")), QByteArray(64 * 1024 * 1024, 'c'));
        QDir().mkpath(path(QStringLiteral("dst")));
        FileOpsService svc;
        const OperationId id = svc.copy({path(QStringLiteral("big.bin"))}, path(QStringLiteral("dst")));
        svc.pause(id);
        QVERIFY(waitState(svc, id, OperationState::Paused));
        svc.cancel(id);
        QVERIFY(waitFinished(svc, id));
        QCOMPARE_STATE(svc.info(id).state, OperationState::Cancelled);
        QVERIFY(!QFile::exists(path(QStringLiteral("dst/big.bin"))));
        QVERIFY(!svc.canUndo());
    }

    void queueRunsInOrderAndSkipsPausedQueuedJobs()
    {
        writeFile(path(QStringLiteral("big.bin")), QByteArray(32 * 1024 * 1024, 'q'));
        writeFile(path(QStringLiteral("a.txt")), "a");
        writeFile(path(QStringLiteral("b.txt")), "b");
        QDir().mkpath(path(QStringLiteral("dst")));
        FileOpsService svc;
        const OperationId first = svc.copy({path(QStringLiteral("big.bin"))}, path(QStringLiteral("dst")));
        svc.pause(first);
        const OperationId second = svc.copy({path(QStringLiteral("a.txt"))}, path(QStringLiteral("dst")));
        const OperationId third = svc.copy({path(QStringLiteral("b.txt"))}, path(QStringLiteral("dst")));
        svc.pause(third);
        QCOMPARE_STATE(svc.info(second).state, OperationState::Queued);

        svc.cancel(first);
        QVERIFY(waitFinished(svc, second));
        QCOMPARE_STATE(svc.info(second).state, OperationState::Completed);
        QCOMPARE_STATE(svc.info(third).state, OperationState::Paused); // still waiting
        svc.resume(third);
        QVERIFY(waitFinished(svc, third));
        QCOMPARE_STATE(svc.info(third).state, OperationState::Completed);
        QVERIFY(svc.isIdle());

        svc.clearFinished();
        QVERIFY(svc.operations().isEmpty());
    }

    void cancelQueuedJob()
    {
        writeFile(path(QStringLiteral("big.bin")), QByteArray(16 * 1024 * 1024, 'x'));
        writeFile(path(QStringLiteral("a.txt")), "a");
        QDir().mkpath(path(QStringLiteral("dst")));
        FileOpsService svc;
        const OperationId first = svc.copy({path(QStringLiteral("big.bin"))}, path(QStringLiteral("dst")));
        svc.pause(first);
        const OperationId second = svc.copy({path(QStringLiteral("a.txt"))}, path(QStringLiteral("dst")));
        svc.cancel(second);
        QCOMPARE_STATE(svc.info(second).state, OperationState::Cancelled);
        svc.resume(first);
        QVERIFY(waitFinished(svc, first));
        QVERIFY(!QFile::exists(path(QStringLiteral("dst/a.txt"))));
    }
};

QTEST_GUILESS_MAIN(TestFileOpsService)
#include "tst_fileopsservice.moc"
