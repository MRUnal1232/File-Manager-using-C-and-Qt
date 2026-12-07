# Qt File Manager: User Manual

Version 1.0

Qt File Manager is a fast file manager for Windows and Linux. It has tabs and a
split view, a copy/move queue you can pause and undo, instant indexed search, a duplicate
finder, a disk-usage map, batch rename and an auto-organiser that tidies folders for you.

## Contents

1. [Installing](#1-installing)
2. [The main window](#2-the-main-window)
3. [Moving around](#3-moving-around)
4. [Working with files](#4-working-with-files)
5. [The operation queue and undo](#5-the-operation-queue-and-undo)
6. [Tabs and split view](#6-tabs-and-split-view)
7. [Places, bookmarks and drives](#7-places-bookmarks-and-drives)
8. [Preview pane](#8-preview-pane)
9. [Search](#9-search)
10. [Duplicate finder](#10-duplicate-finder)
11. [Disk usage](#11-disk-usage)
12. [Batch rename](#12-batch-rename)
13. [Auto-organiser](#13-auto-organiser)
14. [Appearance](#14-appearance)
15. [Keyboard shortcuts](#15-keyboard-shortcuts)
16. [Where settings are stored](#16-where-settings-are-stored)
17. [Troubleshooting](#17-troubleshooting)

---

## 1. Installing

**Windows, installer.** Run `QtFileManager-1.0.0-win64-setup.exe`. No administrator rights are
needed: by default it installs for you only. On the *Select Additional Tasks* page you can add a
desktop icon and an **Open in Qt File Manager** entry to Explorer's right-click menu for folders.
Uninstall from *Settings → Apps*.

**Windows, portable.** Unzip `QtFileManager-1.0.0-win64.zip` anywhere (for example a USB stick)
and run `qfilemanager.exe`.

**Linux.** Make the AppImage executable and run it:

```
chmod +x QtFileManager-1.0.0-x86_64.AppImage
./QtFileManager-1.0.0-x86_64.AppImage
```

You can also start it with a folder to open: `qfilemanager C:\Projects` or
`qfilemanager ~/Downloads`. Without a folder it restores the tabs from last time.

## 2. The main window

```
┌ Menu bar ──────────────────────────────────────────────────────────────┐
│ ◀ ▶ ▲ ⌂   Home › Documents › Reports          [Filter]  view  split     │  toolbar + path bar
├──────────────┬────────────────────────────────────────┬────────────────┤
│ Places       │  Tab 1 │ Tab 2 │ +                      │  Preview       │
│ Bookmarks    │  Name        Size   Type   Modified     │                │
│ Drives       │  …                                      │                │
│──────────────│                                         │                │
│ Folder tree  │                                         │                │
├──────────────┴────────────────────────────────────────┴────────────────┤
│ Operations: copying 3 files … 45 %  [Pause] [Cancel]                    │  operation queue
├────────────────────────────────────────────────────────────────────────┤
│ 12 items · 2 selected (4.1 MB)                       120 GB free of 512 │  status bar
└────────────────────────────────────────────────────────────────────────┘
```

Each panel (Places, folder tree, Preview, Operations, Search) can be closed, moved or floated;
reopen them from the **View** menu.

## 3. Moving around

- **Open** a folder or file: double-click it, or select it and press Enter. Files open in their
  usual application.
- **Back / Forward / Up / Home**: toolbar buttons, or Alt+← / Alt+→ / Alt+↑ / Alt+Home.
- **Path bar**: click a part of the path to jump there. Click the empty space to the right (or
  press Ctrl+L) to type a path, then press Enter.
- **Recent locations**: *Go → Recent Locations*.
- **Filter** the current folder: press Ctrl+F and type; only matching names stay visible.
  Clear the box to see everything again.
- **Views**: Details (Ctrl+1), List (Ctrl+2) or Icons (Ctrl+3). Click a column header to sort.
- **Hidden files**: Ctrl+H shows or hides them.

## 4. Working with files

| To | Do this |
|---|---|
| Copy / cut / paste | Ctrl+C, Ctrl+X, Ctrl+V. Works with Explorer and other file managers too |
| Rename one item | F2, type the name, Enter |
| Rename many items | Select them and press F2 (see [Batch rename](#12-batch-rename)) |
| New folder | Ctrl+Shift+N |
| New empty file | *File → New File* |
| Move to Trash / Recycle Bin | Del |
| Delete permanently | Shift+Del (asks first; cannot be undone) |
| Properties | Alt+Enter: type, size (folders are measured in the background), dates, permissions, owner |
| Drag and drop | Drag to a folder, tab, pane or bookmark. Same drive moves, another drive copies. Hold Ctrl to force a copy, Shift to force a move |

**Name clashes.** When pasted or dropped items already exist, one question lists them all and
asks what to do: **Replace** (folders are merged), **Skip**, or **Keep both** (the new copy is
named `name (1).ext`).

## 5. The operation queue and undo

Copies, moves, Trash and deletes run in the background, one job at a time, in the
**Operations** panel at the bottom. Each row shows progress, speed and time left.

- **Pause / Resume** a job with its buttons; **Cancel** stops it and removes the half-copied file.
- Errors on single items (for example a locked file) are listed in the job without stopping it.
- **Clear finished** removes completed rows.

**Undo** (Ctrl+Z, or *Edit → Undo …*) reverses the last copy, move, Trash, rename, batch
rename, new folder/file or organiser run. The menu item says what it will undo. Up to 50 steps are
kept. A permanent delete cannot be undone.

## 6. Tabs and split view

- **New tab**: Ctrl+T. **Close tab**: Ctrl+W. **Switch**: Ctrl+Tab / Ctrl+Shift+Tab, or
  Ctrl+PageDown / Ctrl+PageUp.
- **Middle-click** a folder to open it in a background tab. Right-click a folder → *Open in New Tab*.
- **Split view** (F3) shows two panes side by side, each with its own tabs. **Tab** switches
  between them. **F5** copies and **F6** moves the selection to the folder shown in the other pane.

Tabs and the split layout are restored the next time you start the app.

## 7. Places, bookmarks and drives

The sidebar on the left has three sections:

- **Places**: Home and your standard folders (Desktop, Documents, Downloads, Pictures …).
- **Bookmarks**: press Ctrl+D (or *Bookmarks → Bookmark This Folder*) to add the current
  folder. Right-click a bookmark to rename it, move it up or down, or remove it. You can also drop
  files onto a bookmark to copy or move them there.
- **Drives**: every mounted drive, updated when USB sticks are plugged in or removed.

## 8. Preview pane

Press Alt+P to show or hide it. Select a file to see:

- **Images**, scaled to fit.
- **Text and source code**, with syntax colouring for C/C++, Python, JavaScript/TypeScript, Java,
  C#, Rust, Go, shell, CMake, JSON, XML/HTML, CSS, SQL and Markdown. Large files show the
  first part.
- **Everything else**: type, size and dates. Several selected items show their count and total size.

## 9. Search

Press Ctrl+Shift+F to open the **Search** panel. Searching works on an index, so results appear
as you type, even across hundreds of thousands of files.

**First, choose what to index.** In the Search panel, click **Index** → *Index Current Folder* or
*Index Home Folder*. Indexing runs in the background (about 100,000 files in a couple of seconds on
an SSD). After that the index updates itself when files change. You can also use
*Tools → Index This Folder for Search*. The **Index** menu also has *Re-index All* and, while
indexing runs, *Stop Indexing*.

**Then type a query.** Words match anywhere in the file name. Add filters to narrow it down:

| Filter | Example | Finds |
|---|---|---|
| words | `invoice 2026` | names containing both words |
| `"…"` | `"final report"` | the exact phrase |
| `type:` | `type:pdf`, `type:image` | an extension, or a category: `image`, `video`, `audio`, `document`, `archive`, `code`, `folder` |
| `ext:` | `ext:cpp,h` | these extensions |
| `size:` | `size:>100MB`, `size:<1k`, `size:1MB..2GB` | by size |
| `modified:` | `modified:7d`, `modified:2w`, `modified:3m`, `modified:>2026-01-31` | changed within a period, or after/before a date |
| `in:` | `in:C:/Projects` | only below this folder |

Example: `report type:pdf size:>1MB modified:30d`.

Double-click a result to open it; right-click for *Show in Folder*. Results show up to
1,000 matches; add words or filters to narrow them.

## 10. Duplicate finder

*Tools → Find Duplicate Files…*

1. Check the **Folder** (the current folder is filled in; **…** picks another), a **Min size** in KB
   to skip tiny files, and whether to **Include hidden files**.
2. Click **Scan** (it becomes **Stop** while running). Files are compared by size, then by a quick
   fingerprint, then by their full contents, so only true duplicates are listed. Hard links to the
   same file are not counted twice.
3. Each group lists identical copies and how much space it wastes. **All but the newest copy are
   ticked for you**; change the ticks, or use **Select** → *All but the oldest* / *None*.
   Right-click a file for *Show in File Manager*.
4. Click **Move Checked to Trash** (undoable), or **Replace Checked with Hard Links…** to keep every
   path but store the data only once (same drive only). If every copy in a group is ticked you
   are warned first.

The status line shows how much space you would get back.

## 11. Disk usage

*Tools → Disk Usage…* (Ctrl+Shift+U) scans the current folder and shows it as a map of
rectangles: the bigger the rectangle, the more space it takes. Each top-level folder has its own
colour, and its contents are drawn inside it. A list beside the map shows the same items with
sizes and percentages.

- **Hover** to see the name, size and file count.
- **Click** a folder to zoom into it; **Up** zooms back out. **Rescan** measures again.
- **Right-click** to *Open* the item or *Show in File Manager*.

## 12. Batch rename

Select several files and press **F2** (or Ctrl+Shift+R, or *Tools → Batch Rename…*).

The preview list updates as you type and shows each **Current name**, **New name** and
**Status**. Problems are shown in red and the **Rename** button stays disabled until they are fixed.

**Find and replace.** Type text in *Find* and *Replace*. Tick **Regular expression** for patterns;
use `\1`, `\2` … in *Replace* for captured groups. Tick **Match case** to be case-sensitive.

**New name pattern.** Build names from these pieces (or pick one from **Presets**):

| Token | Becomes |
|---|---|
| `{name}` | the name without its extension (after find/replace) |
| `{n}` | a counter: 1, 2, 3 … (set **Start at** and **Step**) |
| `{n:3}` | a counter padded to 3 digits: 001, 002 … |
| `{ext}` | the extension, without the dot |
| `{date}` | the file's modified date, `2026-12-07` |
| `{parent}` | the name of the folder it is in |

Example: select holiday photos, set the pattern to `Holiday_{n:3}` → `Holiday_001.jpg`,
`Holiday_002.jpg` …  Numbering follows the current sort order of the folder.

**Case.** Keep, lowercase, UPPERCASE or Title Case. **Keep extension** leaves `.jpg` etc. untouched.

Names that would clash with each other or with existing files, and names Windows doesn't allow
(`CON`, `a:b`, trailing dots …), are flagged before anything changes. Swapping names (a↔b) works.
The whole batch is undone with a single **Ctrl+Z**.

## 13. Auto-organiser

*Tools → Auto-Organiser…* tidies folders with rules like "move PDFs from Downloads to
Documents/PDFs once they are 3 days old".

### Creating a rule

Click **Add Rule** for a blank rule, or the arrow next to it for a ready-made one:

- Move PDFs from Downloads to Documents/PDFs after 3 days
- Sort Downloads into folders by type
- Move old installers in Downloads to Trash after 30 days
- Archive screenshots by year/month

Then edit it on the right:

| Field | Meaning |
|---|---|
| Name | Anything you like |
| Look in | The folder to tidy. Tick **Include subfolders** to look deeper |
| Files matching | Patterns separated by `;`, such as `*.pdf; *.docx`. `*` means every file |
| Older than | Only files not modified for this many days (empty = any age) |
| At least | Only files of at least this size, in MB (empty = any size) |
| Action | **Move to**, **Copy to** or **Move to Trash** |
| Target folder | Where files go. Can be relative to *Look in*, and can use `{type}` (Images, Documents, Videos …), `{ext}`, `{year}`, `{month}` |

Examples of target folders: `C:/Users/me/Documents/PDFs`, `{type}`, `Archive/{year}/{month}`.

Rules are checked **from top to bottom and the first match wins**, so put specific rules above
general ones. Untick a rule to switch it off without deleting it. Changes are saved straight away.
A message under the form tells you if a rule is incomplete.

### Trying it safely

Click **Preview (Dry Run)**. The table lists every file the enabled rules would touch, what would
happen to it and where it would go. **Nothing changes during a preview.**

### Running it

Click **Run Now** and confirm. The files go through the operation queue, so you can watch,
pause or cancel them, and **Ctrl+Z** in the main window undoes the whole run. Files whose names
already exist at the target are kept as `name (1).ext`; nothing is overwritten.

### Running automatically

Tick **Run enabled rules automatically every … min**. While the app is open, the rules run on
that schedule and a message in the status bar says how many files were organised.

## 14. Appearance

*View → Theme*: **System** (follows your desktop), **Light** or **Dark**. The choice is remembered.

## 15. Keyboard shortcuts

| Action | Shortcut |
|---|---|
| Back / Forward | Alt+← / Alt+→ |
| Up / Home | Alt+↑ / Alt+Home |
| Type a path | Ctrl+L |
| Filter this folder | Ctrl+F |
| Show hidden files | Ctrl+H |
| Details / List / Icons view | Ctrl+1 / Ctrl+2 / Ctrl+3 |
| Copy / Cut / Paste | Ctrl+C / Ctrl+X / Ctrl+V |
| Undo | Ctrl+Z |
| Rename (several items: batch rename) | F2 |
| Batch rename | Ctrl+Shift+R |
| New folder | Ctrl+Shift+N |
| Move to Trash | Del |
| Delete permanently | Shift+Del |
| Properties | Alt+Enter |
| New tab / Close tab | Ctrl+T / Ctrl+W |
| Next / Previous tab | Ctrl+Tab / Ctrl+Shift+Tab |
| Split view | F3 |
| Switch pane | Tab |
| Copy / Move to other pane | F5 / F6 |
| Bookmark this folder | Ctrl+D |
| Preview pane | Alt+P |
| Search | Ctrl+Shift+F |
| Disk usage | Ctrl+Shift+U |
| Quit | Ctrl+Q (Linux), Alt+F4 (Windows) |

## 16. Where settings are stored

| What | Windows | Linux |
|---|---|---|
| Window layout, tabs, bookmarks, theme | Registry: `HKEY_CURRENT_USER\Software\QtFileManager\QtFileManager` | `~/.config/QtFileManager/QtFileManager.conf` |
| Search index | `%LOCALAPPDATA%\QtFileManager\QtFileManager\` | `~/.local/share/QtFileManager/QtFileManager/` |
| Organiser rules (`organizer-rules.json`) | `%LOCALAPPDATA%\QtFileManager\QtFileManager\` | `~/.config/QtFileManager/QtFileManager/` |

Deleting these resets the app to its defaults.

## 17. Troubleshooting

| Problem | What to do |
|---|---|
| A search finds nothing | Check that the folder is indexed: Search panel → **Index** shows indexed folders. Remove filters one by one to see which one excludes the file |
| A copy is stuck | Look at the Operations panel: the job may be paused, or waiting for a Replace/Skip answer |
| *Undo* is greyed out | The last action was a permanent delete, or the app was restarted (the undo history is not kept between sessions) |
| The organiser does nothing | Use **Preview (Dry Run)**: if the list is empty, check *Look in*, the patterns and *Older than*. Only enabled (ticked) rules run |
| Automatic organising didn't run | It runs only while the app is open |
| Windows: "Qt6Core.dll / libstdc++-6.dll was not found" | Use the installer or the full zip; don't copy `qfilemanager.exe` on its own |
| Linux: the AppImage doesn't start | Make it executable (`chmod +x`). On systems without FUSE run it with `--appimage-extract-and-run` |
