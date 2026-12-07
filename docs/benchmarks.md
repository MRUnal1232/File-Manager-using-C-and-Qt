# Performance benchmarks

`qfm_bench` (in `benchmarks/`) measures the core engine on a synthetic folder tree it
creates in a scratch folder and deletes afterwards. It is built with the app
(CMake option `QFM_BUILD_BENCHMARKS`, on by default).

## Running it

Always measure a **Release** build; Debug builds are several times slower.

```
qfm_bench                         # 100,000 files, 512 MB copy test
qfm_bench --files 250000          # bigger index
qfm_bench --dir D:/scratch        # measure a specific drive (default: system temp)
qfm_bench --markdown              # also print a Markdown table like the one below
qfm_bench --help
```

In Qt Creator: switch the kit to **Release**, build, then choose **qfm_bench** as the run
target (Projects → Run, add `--markdown` as arguments). On Linux: `build/benchmarks/qfm_bench`.
It needs about 1.5 GB of free space (100,000 small files, a 512 MB file and its copies).

## What is measured

| Area | How |
|---|---|
| Index | Creates N files (100 per folder, ten extensions, 0.1 % of them 2 MB), then times a full crawl into a fresh SQLite index and a second crawl with nothing changed |
| Search | 25 runs of five typical queries against that index; median and 95th percentile |
| Copy | One large random-data file and 2,000 × 4 KB files copied through the operation queue (`FileOpsService`), with `QFile::copy` as a reference. The source file is read once first so every method starts with a warm cache |
| Memory | Peak resident memory of the benchmark process (Windows: peak working set) |

The app's own memory was measured separately by opening it and reading its resident size.

## Results

Reference run, 7 Dec 2026: Ubuntu 24.04 cloud VM, 4 vCPU, 15 GB RAM, SSD-backed disk,
Qt 6.4.2, GCC 13, Release build. `qfm_bench --files 100000 --copy-mb 512 --markdown`

| Area | Measurement | Result |
|---|---|---|
| Index | Full index (101,010 entries: 100,000 files + 1,010 folders) | 1.48 s |
| Index | Index rate | 68,400 entries/s |
| Index | Re-index, nothing changed | 1.48 s |
| Index | Database size | 41.3 MB |
| Search | Name fragment, 10 hits (`file05000`) | 23 ms median / 28 ms p95 |
| Search | Name fragment, 1,000 hits (result limit) (`file`) | 41 ms / 44 ms |
| Search | Extension filter (`type:pdf`, 1,000 hits) | 10 ms / 16 ms |
| Search | Size filter (`size:>1MB`, 100 hits) | 0.22 ms / 0.26 ms |
| Search | Combined filter, no hits (`report type:document modified:7d`) | 27 ms / 29 ms |
| Copy | 512 MB file through the operation queue | 2,169 MB/s |
| Copy | 512 MB file, plain `QFile::copy` (reference) | 627 MB/s |
| Copy | 2,000 × 4 KB files through the operation queue | 40,000 files/s |
| Memory | Peak memory of the benchmark (index + search + copy) | 20.2 MB |
| Memory | App open on an empty folder | 43 MB |
| Memory | App open on a folder with 10,000 files | 68 MB (72 MB peak) |

### Reading the numbers

- **Index**: 100,000 files take about 1.5 s, so even a large home folder is indexed in seconds,
  on a background thread. A re-index currently rewrites every row, so it costs as much as the first
  crawl; between crawls the index is kept current by the file watcher and by the app's own file
  operations, so full re-crawls are rare.
- **Search**: every query answers well under 50 ms at 100,000 files, which feels instant while
  typing. Size and extension filters use database indexes; name fragments scan the name column.
- **Copy**: the queue copies in 1 MiB chunks (so pause and cancel react at once) and is not slower
  than Qt's own copy. On this VM the data was in the OS cache, so the figures show the app's
  overhead, not disk speed; on a real disk both are limited by the drive. Run with
  `--dir` on the drive you care about for real-world numbers.
- **Memory**: the core stays around 20 MB even with a 100,000-entry index, because the index lives in
  the SQLite file on disk, not in memory, and a search returns at most 1,000 results.

## Your results

Add your own runs here (e.g. the Windows PC with the Qt 6.12 MinGW kit):

| Machine | Files | Full index | Search `file05000` | Large-file copy | Peak memory |
|---|---|---|---|---|---|
| Ubuntu 24.04 VM, 4 vCPU (reference) | 100,000 | 1.48 s | 23 ms | 2,169 MB/s | 20.2 MB |
| | | | | | |
