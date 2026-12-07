# Packaging and release

The version number comes from `project(QtFileManager VERSION x.y.z)` in `CMakeLists.txt`.
It is shown by `qfilemanager --version`, written into the Windows `.exe` properties, and used in every
package name. Change it there before a release.

| File | Purpose |
|---|---|
| `packaging/icons/` | App icon: `.svg` (source), `.png` (Linux, window icon), `.ico` (Windows) |
| `packaging/windows/qfilemanager.rc.in` | Icon and version info for `qfilemanager.exe` (filled in by CMake) |
| `packaging/windows/build-release.ps1` | Release build → windeployqt → portable zip → installer |
| `packaging/windows/installer.iss` | Inno Setup 6 installer script |
| `packaging/linux/build-appimage.sh` | Release build → `cmake --install` → linuxdeploy → AppImage |
| `packaging/linux/qfilemanager.desktop`, `.metainfo.xml` | Linux menu entry and software-centre metadata |

## Windows: installer and portable zip

Needs the Qt online-installer layout under `C:\Qt` (a Qt 6 MinGW kit, plus *Tools → MinGW*,
*CMake* and *Ninja*, which Qt Creator installs by default). For the installer, also install
**Inno Setup 6**: <https://jrsoftware.org/isinfo.php> or `winget install JRSoftware.InnoSetup`.

From PowerShell in the repository folder:

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\build-release.ps1
```

What it does:

1. Finds the newest Qt 6 MinGW kit in `C:\Qt` (override: `-QtDir C:\Qt\6.12.1\mingw_64`, or
   `-QtRoot D:\Qt` if Qt lives elsewhere) and puts MinGW, CMake and Ninja on the PATH.
2. Builds a Release in `build-release\` (tests and benchmarks off).
3. Copies `qfilemanager.exe` to `dist\QtFileManager\` and runs
   `windeployqt --release --compiler-runtime --no-translations` on it, which adds the Qt DLLs,
   plugins and the MinGW runtime. SQL drivers other than SQLite are removed.
4. Adds `README.md` and `docs\user-manual.md`, and zips the folder:
   `dist\QtFileManager-<version>-win64.zip`.
5. If Inno Setup is installed, builds `dist\QtFileManager-<version>-win64-setup.exe`
   (skip with `-SkipInstaller`).

The installer installs per user without an admin prompt (users can choose *all users*), adds a
Start-menu entry, and optionally a desktop icon and an **Open in Qt File Manager** entry in
Explorer's folder right-click menu. Keep `AppId` in `installer.iss` unchanged between releases so
new versions upgrade old ones.

**Test before publishing:** run the zip's `qfilemanager.exe` on a PC (or Windows Sandbox) without
Qt installed. A missing-DLL error means windeployqt was not run on that build.

`build-release\`, `dist\` and other `build-*` folders are git-ignored.

## Linux: AppImage

```sh
packaging/linux/build-appimage.sh
```

1. Configures a Release build in `build-appimage/` with install prefix `/usr`, builds it, and
   installs into `build-appimage/AppDir` (binary, `.desktop` file, metainfo and icons).
2. Downloads `linuxdeploy` and `linuxdeploy-plugin-qt` into `~/.cache/qfm-linuxdeploy` on the
   first run.
3. Bundles Qt and other libraries into the AppDir, removes SQL drivers other than SQLite, and
   writes `build-appimage/QtFileManager-<version>-x86_64.AppImage`.

Options: `QMAKE=~/Qt/6.12.1/gcc_64/bin/qmake` to bundle a specific Qt (default: `qmake6` on the
PATH), `BUILD_DIR=…`, `TOOLS_DIR=…`.

Build on the **oldest** distribution you want to support (for example Ubuntu 22.04): an AppImage
runs on systems with the same or a newer glibc. Without FUSE (containers, WSL), the script sets
`APPIMAGE_EXTRACT_AND_RUN=1` automatically; users in the same situation can run the AppImage
with `--appimage-extract-and-run`.

Plain install instead of an AppImage (for distribution packages):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j
sudo cmake --install build
```

## Release checklist

1. Bump the version in `CMakeLists.txt` (and the release entry in `qfilemanager.metainfo.xml`).
2. All tests pass: `ctest --test-dir build --output-on-failure`.
3. Run `qfm_bench` on a Release build; add the result to `docs/benchmarks.md` if it changed.
4. Build the Windows zip and installer; try them on a machine without Qt.
5. Build the AppImage on the oldest supported distribution; try it on another one.
6. Tag the commit (`git tag v1.0.0`) and attach the zip, installer and AppImage to a GitHub release.
