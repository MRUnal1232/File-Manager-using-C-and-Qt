// Performance benchmarks for the Qt File Manager core.
//
// Measures, on a synthetic folder tree it creates (and removes afterwards):
//   1. Index time   - full SQLite crawl of N files, then an incremental re-crawl
//   2. Search time  - latency of typical queries against that index
//   3. Copy speed   - one large file and many small files through FileOpsService,
//                     compared with a plain QFile::copy baseline
//   4. Memory       - peak resident memory of this process
//
// Usage: qfm_bench [--files 100000] [--copy-mb 512] [--small-files 2000]
//                  [--dir <scratch folder>] [--keep] [--markdown]

#include "search/searchindex.h"
#include "search/searchquery.h"
#include "services/fileopsservice.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

#include <algorithm>
#include <cstdio>

#if defined(Q_OS_WIN)
#  include <windows.h>
#  include <psapi.h>
#elif defined(Q_OS_LINUX)
#  include <QRegularExpression>
#else
#  include <sys/resource.h>
#endif

namespace {

QTextStream out(stdout);

// Peak resident set size of this process, in bytes (0 if unknown).
qint64 peakMemoryBytes()
{
#if defined(Q_OS_WIN)
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return qint64(pmc.PeakWorkingSetSize);
    return 0;
#elif defined(Q_OS_LINUX)
    QFile f(QStringLiteral("/proc/self/status"));
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    const QString text = QString::fromLatin1(f.readAll());
    const auto m = QRegularExpression(QStringLiteral("VmHWM:\\s+(\\d+) kB")).match(text);
    return m.hasMatch() ? m.captured(1).toLongLong() * 1024 : 0;
#else
    rusage usage {};
    getrusage(RUSAGE_SELF, &usage);
    return qint64(usage.ru_maxrss); // bytes on macOS
#endif
}

QString mb(qint64 bytes) { return QString::number(double(bytes) / (1024.0 * 1024.0), 'f', 1) + QStringLiteral(" MB"); }
QString ms(double v) { return QString::number(v, 'f', v < 10 ? 2 : 0) + QStringLiteral(" ms"); }
QString secs(qint64 msec) { return QString::number(double(msec) / 1000.0, 'f', 2) + QStringLiteral(" s"); }

struct Row { QString area, metric, value; };
QList<Row> g_rows;

void report(const QString &area, const QString &metric, const QString &value)
{
    g_rows.append({area, metric, value});
    out << "  " << metric.leftJustified(42, QLatin1Char('.')) << ' ' << value << Qt::endl;
}

// Creates `count` small files spread over a two-level folder tree
// (100 files per folder), with a realistic mix of extensions.
qint64 generateTree(const QString &root, int count)
{
    static const char *exts[] = {"txt", "pdf", "jpg", "png", "cpp", "h", "mp3", "docx", "zip", "md"};
    QDir().mkpath(root);
    const QByteArray payload(256, 'x');
    qint64 created = 0;
    for (int i = 0; i < count; ++i) {
        const int dir = i / 100;
        const QString folder = root + QStringLiteral("/group%1/folder%2").arg(dir / 100, 3, 10, QLatin1Char('0'))
                                          .arg(dir % 100, 2, 10, QLatin1Char('0'));
        if (i % 100 == 0)
            QDir().mkpath(folder);
        QFile f(folder + QStringLiteral("/file%1_%2.%3").arg(i, 6, 10, QLatin1Char('0'))
                                 .arg(QRandomGenerator::global()->bounded(1000))
                                 .arg(QLatin1String(exts[i % 10])));
        if (f.open(QIODevice::WriteOnly)) {
            // A few larger files so size: filters have something to find.
            f.write(i % 1000 == 0 ? QByteArray(2 * 1024 * 1024, 'y') : payload);
            ++created;
        }
    }
    return created;
}

bool waitForQueue(fm::FileOpsService &ops, int timeoutMs)
{
    if (ops.isIdle())
        return true;
    QEventLoop loop;
    QObject::connect(&ops, &fm::FileOpsService::idle, &loop, &QEventLoop::quit);
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    loop.exec();
    return ops.isIdle();
}

qint64 copyTimed(fm::FileOpsService &ops, const QStringList &sources, const QString &dest)
{
    QDir().mkpath(dest);
    QElapsedTimer t;
    t.start();
    ops.copy(sources, dest);
    if (!waitForQueue(ops, 30 * 60 * 1000))
        return -1;
    return t.elapsed();
}

QString throughput(qint64 bytes, qint64 msec)
{
    if (msec <= 0)
        return QStringLiteral("n/a");
    return QString::number(double(bytes) / (1024.0 * 1024.0) / (double(msec) / 1000.0), 'f', 0)
           + QStringLiteral(" MB/s");
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("qfm_bench"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Qt File Manager performance benchmarks"));
    parser.addHelpOption();
    QCommandLineOption filesOpt(QStringLiteral("files"), QStringLiteral("Files to index (default 100000)."),
                                QStringLiteral("n"), QStringLiteral("100000"));
    QCommandLineOption copyOpt(QStringLiteral("copy-mb"), QStringLiteral("Size of the large copy test file (default 512)."),
                               QStringLiteral("mb"), QStringLiteral("512"));
    QCommandLineOption smallOpt(QStringLiteral("small-files"), QStringLiteral("Small files in the copy test (default 2000)."),
                                QStringLiteral("n"), QStringLiteral("2000"));
    QCommandLineOption dirOpt(QStringLiteral("dir"), QStringLiteral("Scratch folder (default: system temp). Use the drive you want to measure."),
                              QStringLiteral("path"));
    QCommandLineOption keepOpt(QStringLiteral("keep"), QStringLiteral("Keep the generated files."));
    QCommandLineOption mdOpt(QStringLiteral("markdown"), QStringLiteral("Print a Markdown results table at the end."));
    parser.addOptions({filesOpt, copyOpt, smallOpt, dirOpt, keepOpt, mdOpt});
    parser.process(app);

    const int fileCount = std::max(100, parser.value(filesOpt).toInt());
    const qint64 copyMb = std::max(1, parser.value(copyOpt).toInt());
    const int smallFiles = std::max(10, parser.value(smallOpt).toInt());

    QTemporaryDir scratch(parser.isSet(dirOpt) ? parser.value(dirOpt) + QStringLiteral("/qfm-bench-XXXXXX")
                                               : QDir::tempPath() + QStringLiteral("/qfm-bench-XXXXXX"));
    if (!scratch.isValid()) {
        out << "Cannot create scratch folder: " << scratch.errorString() << Qt::endl;
        return 1;
    }
    scratch.setAutoRemove(!parser.isSet(keepOpt));
    const QString root = scratch.path();

    out << "Qt File Manager benchmarks" << Qt::endl
        << "  " << QSysInfo::prettyProductName() << ", " << QSysInfo::currentCpuArchitecture()
        << ", Qt " << qVersion() << Qt::endl
        << "  Scratch folder: " << QDir::toNativeSeparators(root) << Qt::endl << Qt::endl;

    // 1. Index -------------------------------------------------------------
    out << "[1/4] Indexing " << fileCount << " files" << Qt::endl;
    const QString tree = root + QStringLiteral("/tree");
    QElapsedTimer t;
    t.start();
    const qint64 created = generateTree(tree, fileCount);
    report(QStringLiteral("Setup"), QStringLiteral("Create %1 test files").arg(created), secs(t.elapsed()));

    const QString dbDir = root + QStringLiteral("/db");
    QDir().mkpath(dbDir);
    qint64 indexed = 0;
    {
        fm::search::SearchIndex index(dbDir + QStringLiteral("/index.sqlite"));
        if (!index.isOpen()) {
            out << "Cannot open index: " << index.lastError() << Qt::endl;
            return 1;
        }
        t.restart();
        indexed = index.indexTree(tree);
        const qint64 fullMs = t.elapsed();
        report(QStringLiteral("Index"), QStringLiteral("Full index (%1 entries)").arg(indexed), secs(fullMs));
        report(QStringLiteral("Index"), QStringLiteral("Index rate"),
               QString::number(fullMs > 0 ? indexed * 1000 / fullMs : 0) + QStringLiteral(" entries/s"));

        t.restart();
        index.indexTree(tree);
        report(QStringLiteral("Index"), QStringLiteral("Re-index, nothing changed"), secs(t.elapsed()));
        qint64 dbBytes = 0;
        for (const QFileInfo &fi : QDir(dbDir).entryInfoList(QDir::Files))
            dbBytes += fi.size(); // includes the -wal file
        report(QStringLiteral("Index"), QStringLiteral("Database size"), mb(dbBytes));

        // 2. Search ---------------------------------------------------------
        out << Qt::endl << "[2/4] Search latency (median / 95th percentile of 25 runs)" << Qt::endl;
        const QStringList queries = {
            // name fragment matching 10 files, e.g. "file05000" -> file050000..file050009
            QStringLiteral("file%1").arg(fileCount / 20, 5, 10, QLatin1Char('0')),
            QStringLiteral("file"),              // name fragment, every file (limit 1000)
            QStringLiteral("type:pdf"),          // extension filter
            QStringLiteral("size:>1MB"),         // size filter
            QStringLiteral("report type:document modified:7d"), // combined, no hits
        };
        for (const QString &q : queries) {
            const auto query = fm::search::parseQuery(q);
            QList<double> runs;
            int hits = 0;
            for (int i = 0; i < 25; ++i) {
                QElapsedTimer st;
                st.start();
                hits = int(index.search(query).size());
                runs.append(double(st.nsecsElapsed()) / 1e6);
            }
            std::sort(runs.begin(), runs.end());
            report(QStringLiteral("Search"), QStringLiteral("\"%1\" (%2 hits)").arg(q).arg(hits),
                   ms(runs.at(runs.size() / 2)) + QStringLiteral(" / ") + ms(runs.at(int(runs.size() * 0.95))));
        }
    }

    // 3. Copy --------------------------------------------------------------
    out << Qt::endl << "[3/4] Copy throughput" << Qt::endl;
    const QString src = root + QStringLiteral("/copy-src");
    QDir().mkpath(src);
    const QString big = src + QStringLiteral("/large.bin");
    {
        QFile f(big);
        if (!f.open(QIODevice::WriteOnly)) {
            out << "Cannot create " << big << Qt::endl;
            return 1;
        }
        QByteArray chunk(1024 * 1024, Qt::Uninitialized);
        for (auto &c : chunk)
            c = char(QRandomGenerator::global()->bounded(256));
        for (qint64 i = 0; i < copyMb; ++i)
            f.write(chunk);
    }
    const qint64 bigBytes = copyMb * 1024 * 1024;

    // Read the file once so both copy methods start with the same (warm) cache.
    {
        QFile f(big);
        if (f.open(QIODevice::ReadOnly))
            while (!f.read(4 * 1024 * 1024).isEmpty()) {}
    }
    fm::FileOpsService ops;
    const qint64 bigMs = copyTimed(ops, {big}, root + QStringLiteral("/copy-dst1"));
    report(QStringLiteral("Copy"), QStringLiteral("%1 MB file, operation queue").arg(copyMb), throughput(bigBytes, bigMs));

    t.restart();
    QFile::copy(big, root + QStringLiteral("/baseline.bin"));
    const qint64 baseMs = t.elapsed();
    QFile::remove(root + QStringLiteral("/baseline.bin"));
    report(QStringLiteral("Copy"), QStringLiteral("%1 MB file, plain QFile::copy (reference)").arg(copyMb),
           throughput(bigBytes, baseMs));

    const QString smallDir = src + QStringLiteral("/small");
    QDir().mkpath(smallDir);
    const QByteArray small(4096, 's');
    for (int i = 0; i < smallFiles; ++i) {
        QFile f(smallDir + QStringLiteral("/s%1.dat").arg(i));
        if (f.open(QIODevice::WriteOnly))
            f.write(small);
    }
    const qint64 smallMs = copyTimed(ops, {smallDir}, root + QStringLiteral("/copy-dst2"));
    report(QStringLiteral("Copy"), QStringLiteral("%1 x 4 KB files, operation queue").arg(smallFiles),
           smallMs > 0 ? QString::number(qint64(smallFiles) * 1000 / smallMs) + QStringLiteral(" files/s") : QStringLiteral("n/a"));

    // 4. Memory ------------------------------------------------------------
    out << Qt::endl << "[4/4] Memory" << Qt::endl;
    report(QStringLiteral("Memory"), QStringLiteral("Peak memory of this run"), mb(peakMemoryBytes()));

    if (parser.isSet(mdOpt)) {
        out << Qt::endl << "| Area | Measurement | Result |" << Qt::endl << "|---|---|---|" << Qt::endl;
        for (const Row &r : std::as_const(g_rows))
            out << "| " << r.area << " | " << QString(r.metric).replace(QLatin1Char('|'), QStringLiteral("\\|"))
                << " | " << r.value << " |" << Qt::endl;
    }
    out << Qt::endl << (scratch.autoRemove() ? "Cleaning up..." : "Kept files in the scratch folder.") << Qt::endl;
    return 0;
}
