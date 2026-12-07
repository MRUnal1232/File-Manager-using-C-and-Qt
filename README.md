# Qt File Manager

A fast, cross-platform desktop file manager written in C++17 with Qt 6 Widgets.

## Status

| Phase | Scope | State |
|---|---|---|
| 1. Setup & UI skeleton | CMake project, main window, folder tree, details/list/icon views, back/forward/up/home, breadcrumb path bar | Done |
| 2. Core file operations | Threaded operation queue: copy, move, Trash, permanent delete; pause/resume/cancel; progress, speed and ETA; undo | Done |
| 3. Usability | Tabs, split view, bookmarks, preview pane, themes | Next |
| 4. Advanced features | Indexed search, duplicate finder, disk-usage visualiser | Planned |
| 5. Organiser & polish | Rule engine, batch rename | Planned |

## Features so far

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

## Architecture

```
src/
  core/                       QtCore only, unit-tested headless
    navigationcontroller.*    Controller: current folder, history stacks, recent locations
    services/fileoperation.*  Operation/undo data types
    services/fileopsservice.* Service: threaded queue, pause/resume/cancel, undo log
    platform/trash.*          Platform layer: Trash / Recycle Bin, restore
  ui/                         Qt Widgets
    mainwindow.*              Views, actions, menus, drag and drop
    pathbar.*                 Breadcrumb / editable path bar
    operationqueuewidget.*    Progress rows with pause/resume/cancel
    propertiesdialog.*        Item properties
tests/                        QtTest unit tests
```

Heavy work runs on a dedicated `QThreadPool`; progress reaches the UI through queued signals.
All writes go through `FileOpsService` (the file-system models are read-only), so every change
is queued, cancellable and undoable.

## Building

Requirements: CMake ≥ 3.16, a C++17 compiler, Qt ≥ 6.2 (Core, Concurrent, Widgets, Test).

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

To make a self-contained Windows folder: `windeployqt build\Release\qfilemanager.exe`.
