# Qt File Manager

A fast, cross-platform desktop file manager written in C++17 with Qt 6 Widgets.

## Status

| Phase | Scope | State |
|---|---|---|
| 1. Setup & UI skeleton | CMake project, main window, folder tree, details/list/icon views, back/forward/up/home, breadcrumb path bar | Done |
| 2. Core file operations | Threaded operation queue: copy, move, Trash, permanent delete; pause/resume/cancel; progress, speed and ETA; undo | Done |
| 3. Usability | Tabs, split view, bookmarks & Places sidebar, preview pane, light/dark themes | Done |
| 4. Advanced features | Indexed search, duplicate finder, disk-usage visualiser | Done |
| 5. Organiser & polish | Rule-based auto-organiser with dry run and scheduler, batch rename | Done |
| 6. Performance & release | Benchmarks, Windows installer and portable zip, Linux AppImage, user manual | Done |

Documentation: [User manual](docs/user-manual.md) · [Benchmarks](docs/benchmarks.md) · [Packaging](docs/packaging.md)

## Features

- Folder tree + details / list / icon views (Ctrl+1/2/3), sortable columns, lazy loading via `QFileSystemModel`
- Breadcrumb path bar (click to type a path, Ctrl+L), back/forward/up/home (Alt+←/→/↑/Home), recent locations
- Filter the current folder (Ctrl+F), show hidden files (Ctrl+H)
- Copy / cut / paste (Ctrl+C/X/V, interoperates with Explorer and GNOME clipboards), rename (F2),
  Move to Trash (Del), Delete permanently (Shift+Del, with confirmation), new folder / file
- Drag and drop: move within a drive, copy across drives; hold Ctrl to copy, Shift to move
- Properties dialog (type, size computed in the background, dates, permissions, owner)
- **Operation queue** (bottom dock): one job at a time on a worker thread, chunked 1 MiB copies so
  pause/cancel react instantly, bytes / speed / time remaining, per-item errors that don't abort the job,
  conflict policies (auto-rename `name (1).ext`, overwrite, skip), partial files removed on cancel
- **Undo** (Ctrl+Z) for copy, move, Trash, rename and new folder/file — up to 50 steps
- **Tabs**: Ctrl+T new, Ctrl+W close, Ctrl+Tab / Ctrl+Shift+Tab switch, middle-click a folder to open it
  in a background tab; tabs and split state are restored on the next start
- **Split view** (F3): two independent panes, each with its own tabs; Tab switches side,
  F5 copies and F6 moves the selection to the other pane
- **Places sidebar**: Home and standard folders, bookmarks (Ctrl+D, rename/reorder/remove from the
  right-click menu) and drives (refreshed when USB drives come and go)
- **Preview pane** (Alt+P): images scaled to fit, text and source code with syntax highlighting
  (C/C++, Python, JS/TS, Java, C#, Rust, Go, shell, CMake, JSON, XML/HTML, CSS, SQL, Markdown),
  file details for everything else; loaded on a worker thread
- **Themes**: View → Theme → System / Light / Dark
- **Indexed search** (Ctrl+Shift+F): SQLite index of chosen folders (Search → Index), kept current by
  `QFileSystemWatcher` and by the app's own file operations. Query filters:
  `report size:>100MB type:pdf modified:7d`, `size:1MB..2GB`, `type:image|video|audio|document|archive|code|folder`,
  `ext:cpp,h`, `modified:>2026-01-31`, `in:C:/Projects`, `"exact phrase"`. 100,000 files index in ~1.5 s; queries take under 50 ms
- **Duplicate finder** (Tools menu): groups by size, then SHA-256 of the first 64 KiB, then a full SHA-256;
  hard links aren't counted twice. Auto-selects all but the newest copy; move to Trash (undoable) or replace with hard links
- **Disk usage** (Ctrl+Shift+U): squarified treemap of the current folder, two levels deep; click to zoom, right-click to open
- **Name conflicts**: paste, drag and drop, F5/F6 ask Replace / Skip / Keep both when names clash
- **Batch rename** (Ctrl+Shift+R, or F2 with several items selected): find/replace (plain or regex with
  `\1` groups), name templates `{name} {n} {n:3} {ext} {date} {parent}`, case changes, live preview
  that flags clashes and invalid names; the whole batch is one undo step (swaps like a↔b work)
- **Auto-organiser** (Tools menu): rules such as "move `*.pdf` from Downloads to Documents/PDFs after
  3 days"; match by pattern, age and size; move, copy or send to Trash; targets can use
  `{type} {ext} {year} {month}`; Preview (Dry Run) shows exactly what would happen; optional
  automatic run every N minutes; runs go through the operation queue and are undoable.
  Rules are stored in `organizer-rules.json` in the app's config folder

## Architecture

```
src/
  core/                       QtCore only, unit-tested headless
    navigationcontroller.*    Controller: current folder, history stacks, recent locations
    bookmarkstore.*           Bookmarked folders, persisted in QSettings
    preview/textpreview.*     Text detection, encoding and truncation for the preview pane
    search/searchquery.*      Query parser (size:/type:/ext:/modified:/in:)
    search/searchindex.*      SQLite index: crawl, incremental refresh, queries
    search/searchservice.*    Background indexing, file watching, async search
    duplicates/duplicatefinder.*  Size → partial hash → full hash; hard-link replacement
    diskusage/diskanalyzer.*  Recursive size tree and squarified treemap layout
    rename/batchrename.*      Batch rename: find/replace, templates, clash detection
    organizer/rule.*          Organiser rules, planning (dry run), JSON storage
    organizer/organizerservice.*  Rule storage, async planning, scheduler, applying via the queue
    services/fileoperation.*  Operation/undo data types
    services/fileopsservice.* Service: threaded queue, pause/resume/cancel, undo log
    platform/trash.*          Platform layer: Trash / Recycle Bin, restore
  ui/                         Qt Widgets
    mainwindow.*              Tabs, split view, actions, menus, session restore
    filepane.*                One tab: its own history, model, view mode, filter, drag and drop
    placespanel.*             Sidebar: places, bookmarks, drives
    previewpane.*             Image / text / info preview (async)
    codehighlighter.*         Regex syntax highlighter for the preview
    thememanager.*            System / light / dark themes
    searchpanel.*             Search dock
    duplicatesdialog.*        Duplicate review and clean-up
    diskusagedialog.*, treemapwidget.*  Disk usage view
    conflictprompt.*          Replace / Skip / Keep both dialog
    batchrenamedialog.*       Batch rename with live preview
    organizerdialog.*         Rule editor, dry-run preview, schedule
    pathbar.*                 Breadcrumb / editable path bar
    operationqueuewidget.*    Progress rows with pause/resume/cancel
    propertiesdialog.*        Item properties
tests/                        QtTest unit tests
benchmarks/qfm_bench.cpp      Performance benchmarks (docs/benchmarks.md)
packaging/                    Icons, Windows installer, Linux AppImage (docs/packaging.md)
docs/                         User manual, benchmarks, packaging
```

Heavy work runs on a dedicated `QThreadPool`; progress reaches the UI through queued signals.
All writes go through `FileOpsService` (the file-system models are read-only), so every change
is queued, cancellable and undoable.

## Building

Requirements: CMake ≥ 3.16, a C++17 compiler, Qt ≥ 6.2 (Core, Concurrent, Sql with the SQLite driver, Widgets, Test).

**Qt Creator:** File → Open File or Project → `CMakeLists.txt` → pick a Qt 6 kit → Run.

**Command line (Windows, MSVC kit from the Qt installer):**

```bat
cmake -S . -B build -DCMAKE_PREFIX_PATH=C:\Qt\6.8.0\msvc2022_64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
build\Release\qfilemanager.exe
```

**Linux (Debian/Ubuntu):**

```sh
sudo apt install cmake g++ qt6-base-dev
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
./build/qfilemanager
```

**Performance benchmarks:** build in Release and run `qfm_bench --markdown` (see [docs/benchmarks.md](docs/benchmarks.md)).

## Packaging

- **Windows** installer and portable zip: `powershell -ExecutionPolicy Bypass -File packaging\windows\build-release.ps1`
  (uses windeployqt; the installer needs [Inno Setup 6](https://jrsoftware.org/isinfo.php))
- **Linux** AppImage: `packaging/linux/build-appimage.sh` (uses linuxdeploy)

Details in [docs/packaging.md](docs/packaging.md).
