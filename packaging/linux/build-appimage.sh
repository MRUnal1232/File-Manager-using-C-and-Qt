#!/usr/bin/env bash
# Builds QtFileManager-<version>-x86_64.AppImage with linuxdeploy.
#
# Usage (from anywhere):   packaging/linux/build-appimage.sh
# Options (environment):
#   QMAKE=/path/to/qmake6     Qt to bundle (default: qmake6 or qmake on PATH)
#   BUILD_DIR=build-appimage  Build folder (default, relative to the repo)
#   TOOLS_DIR=~/.cache/qfm-linuxdeploy  Where the linuxdeploy tools are kept
#
# Needs: cmake, a C++17 compiler, Qt 6 (Core, Concurrent, Sql, Widgets) and
# curl or wget for the first run. Build on the oldest distribution you want to
# support: the AppImage runs on systems with the same or a newer glibc.
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-build-appimage}"
case "$BUILD_DIR" in /*) ;; *) BUILD_DIR="$REPO/$BUILD_DIR" ;; esac
APPDIR="$BUILD_DIR/AppDir"
TOOLS_DIR="${TOOLS_DIR:-$HOME/.cache/qfm-linuxdeploy}"
ARCH="$(uname -m)"

QMAKE="${QMAKE:-$(command -v qmake6 || command -v qmake || true)}"
if [ -z "$QMAKE" ]; then
    echo "error: qmake6 not found. Install Qt 6 or set QMAKE=/path/to/Qt/6.x/gcc_64/bin/qmake" >&2
    exit 1
fi
QT_PREFIX="$("$QMAKE" -query QT_INSTALL_PREFIX)"
VERSION="$(sed -n 's/^project(QtFileManager VERSION \([0-9.]*\).*/\1/p' "$REPO/CMakeLists.txt")"
echo "==> Qt File Manager $VERSION, Qt from $QT_PREFIX"

# 1. Build and install into AppDir/usr
cmake -S "$REPO" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
      -DCMAKE_PREFIX_PATH="$QT_PREFIX" -DQFM_BUILD_TESTS=OFF -DQFM_BUILD_BENCHMARKS=OFF
cmake --build "$BUILD_DIR" --parallel
rm -rf "$APPDIR"
DESTDIR="$APPDIR" cmake --install "$BUILD_DIR"

# 2. Fetch linuxdeploy and its Qt plugin once
mkdir -p "$TOOLS_DIR"
fetch() {
    local url="$1"
    local out
    out="$TOOLS_DIR/$(basename "$url")"
    if [ ! -x "$out" ]; then
        echo "==> Downloading $(basename "$url")"
        if command -v curl >/dev/null; then curl -fL -o "$out" "$url"; else wget -O "$out" "$url"; fi
        chmod +x "$out"
    fi
}
fetch "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-$ARCH.AppImage"
fetch "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-$ARCH.AppImage"

# AppImages need FUSE to run; without it (containers, some CI) they unpack and run instead.
if [ ! -e /dev/fuse ]; then export APPIMAGE_EXTRACT_AND_RUN=1; fi

# 3. Bundle Qt and the other libraries, then write the AppImage
export QMAKE
export PATH="$TOOLS_DIR:$PATH"           # so linuxdeploy finds the Qt plugin
export LD_LIBRARY_PATH="$QT_PREFIX/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export LINUXDEPLOY_OUTPUT_VERSION="$VERSION"
cd "$BUILD_DIR"
"$TOOLS_DIR/linuxdeploy-$ARCH.AppImage" --appdir "$APPDIR" \
    --desktop-file "$APPDIR/usr/share/applications/qfilemanager.desktop" \
    --icon-file "$REPO/packaging/icons/qfilemanager.png" \
    --plugin qt

# Only the SQLite driver is used. Drop the others: they need libpq, ODBC, ...
# which may be missing on the user's system.
find "$APPDIR/usr/plugins/sqldrivers" -name 'libqsql*.so' ! -name 'libqsqlite.so' -delete 2>/dev/null || true

"$TOOLS_DIR/linuxdeploy-$ARCH.AppImage" --appdir "$APPDIR" --output appimage

OUT="$(ls -t "$BUILD_DIR"/*.AppImage | head -1)"
FINAL="$BUILD_DIR/QtFileManager-$VERSION-$ARCH.AppImage"
[ "$OUT" = "$FINAL" ] || mv "$OUT" "$FINAL"
echo "==> Done: $FINAL"
