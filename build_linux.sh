#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"

usage() {
    cat <<'EOF'
Usage: ./build_linux.sh [options]

  --qt-dir DIR         Qt 6 installation prefix (the folder that contains bin/qmake),
                       for example ~/Qt/6.7.3/gcc_64. Default: the Qt 6 of the system.
  --nuclear-data DIR   Folder that contains cross_sections.xml. Its contents are bundled
                       into <install folder>/data, where the program loads them at the
                       first start (the counterpart of -NuclearData in build_windows.ps1).
  --formats LIST       Comma separated: appimage,deb,rpm (default: all three).
  --run-tests          Build and run the portable tests before packaging.
  --skip-build         Reuse the existing build folder; only stage and package.
  --jobs N             Parallel compile jobs (default: number of CPU cores).
  --build-dir DIR      Build folder (default: build-linux).
  --output-dir DIR     Where the packages are written (default: packaging/linux/Output).
  -h, --help           Show this text.

Environment: KEFF_MAINTAINER sets the Maintainer field of the .deb
(default "Solomon Lim"); CXX selects the compiler.
EOF
}

die() { echo "error: $*" >&2; exit 1; }
step() { echo; echo "==> $*"; }

QT_DIR=""
NUCLEAR_DATA=""
FORMATS="appimage,deb,rpm"
RUN_TESTS=0
SKIP_BUILD=0
JOBS="$(nproc 2>/dev/null || echo 2)"
BUILD_DIR="$ROOT/build-linux"
OUT_DIR="$ROOT/packaging/linux/Output"

while [ $# -gt 0 ]; do
    case "$1" in
        --qt-dir)       QT_DIR="${2:?}"; shift 2 ;;
        --nuclear-data) NUCLEAR_DATA="${2:?}"; shift 2 ;;
        --formats)      FORMATS="${2:?}"; shift 2 ;;
        --run-tests)    RUN_TESTS=1; shift ;;
        --skip-build)   SKIP_BUILD=1; shift ;;
        --jobs)         JOBS="${2:?}"; shift 2 ;;
        --build-dir)    BUILD_DIR="$(realpath -m "${2:?}")"; shift 2 ;;
        --output-dir)   OUT_DIR="$(realpath -m "${2:?}")"; shift 2 ;;
        -h|--help)      usage; exit 0 ;;
        *)              usage >&2; die "unknown option: $1" ;;
    esac
done

[ "$(uname -s)" = "Linux" ] || die "this script runs on Linux only."
[ "$(uname -m)" = "x86_64" ] || die "the packages are built for x86_64 (amd64); this machine is $(uname -m)."

want() { case ",$FORMATS," in *",$1,"*) return 0 ;; *) return 1 ;; esac; }
for f in ${FORMATS//,/ }; do
    case "$f" in appimage|deb|rpm) ;; *) die "unknown format '$f' (use appimage, deb, rpm)." ;; esac
done

need() { command -v "$1" >/dev/null 2>&1 || die "'$1' was not found. $2"; }
need cmake  "Install CMake 3.21 or later."
need curl   "It downloads the AppImage tools once."
need readelf "Install binutils."
want deb && need dpkg-deb "Install dpkg (apt install dpkg-dev)."
want rpm && need rpmbuild "Install rpm-build (Fedora) or rpm (Debian, Ubuntu)."

VERSION="$(sed -n 's/^project(KEFF VERSION \([0-9][0-9.]*\).*/\1/p' CMakeLists.txt | head -n1)"
[ -n "$VERSION" ] || die "could not read the version from CMakeLists.txt."

QMAKE=""
if [ -n "$QT_DIR" ]; then
    QT_DIR="$(realpath "$QT_DIR")"
    [ -x "$QT_DIR/bin/qmake" ] || die "$QT_DIR/bin/qmake not found; --qt-dir must be the Qt prefix, for example ~/Qt/6.7.3/gcc_64."
    QMAKE="$QT_DIR/bin/qmake"
else
    for candidate in qmake6 qmake-qt6 /usr/lib/qt6/bin/qmake6 qmake; do
        if command -v "$candidate" >/dev/null 2>&1; then
            if [ "$("$candidate" -query QT_VERSION 2>/dev/null | cut -d. -f1)" = "6" ]; then QMAKE="$(command -v "$candidate")"; break; fi
        fi
    done
    [ -n "$QMAKE" ] || die "no Qt 6 found. Install qt6-base-dev (or pass --qt-dir)."
fi
QT_VERSION="$("$QMAKE" -query QT_VERSION)"
QT_LIBDIR="$("$QMAKE" -query QT_INSTALL_LIBS)"
QT_PLUGINDIR="$("$QMAKE" -query QT_INSTALL_PLUGINS)"
echo "KEFF $VERSION, Qt $QT_VERSION ($QMAKE)"

GENERATOR=()
command -v ninja >/dev/null 2>&1 && GENERATOR=(-G Ninja)
PREFIX_ARGS=()
[ -n "$QT_DIR" ] && PREFIX_ARGS=(-DCMAKE_PREFIX_PATH="$QT_DIR")

if [ "$SKIP_BUILD" = 0 ]; then
    step "Configure"
    cmake -S "$ROOT" -B "$BUILD_DIR" "${GENERATOR[@]}" -DCMAKE_BUILD_TYPE=Release "${PREFIX_ARGS[@]}"
    step "Build the application"
    cmake --build "$BUILD_DIR" --target keff -j "$JOBS"
fi
[ -x "$BUILD_DIR/keff" ] || die "$BUILD_DIR/keff does not exist; run without --skip-build."

if [ "$RUN_TESTS" = 1 ]; then
    step "Build and run the portable tests"
    cmake --build "$BUILD_DIR" --target geometry_test model_test reactor_test -j "$JOBS"
    export LD_LIBRARY_PATH="$QT_LIBDIR${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    "$BUILD_DIR/geometry_test"
    "$BUILD_DIR/model_test"
    QT_QPA_PLATFORM=offscreen "$BUILD_DIR/reactor_test"
fi

APPDIR="$BUILD_DIR/AppDir"
step "Stage the install tree in $APPDIR"
rm -rf "$APPDIR"
cmake --install "$BUILD_DIR" --prefix "$APPDIR/usr"

if [ -n "$NUCLEAR_DATA" ]; then
    step "Bundle the nuclear data"
    [ -d "$NUCLEAR_DATA" ] || die "$NUCLEAR_DATA is not a folder."
    index="$(find "$NUCLEAR_DATA" -maxdepth 2 -name cross_sections.xml | head -n1)"
    [ -n "$index" ] || die "No cross_sections.xml was found in $NUCLEAR_DATA."
    placeholders="$(find "$NUCLEAR_DATA" -type f -name '*.h5' -size -1024c | head -n10)"
    if [ -n "$placeholders" ]; then
        die "some data files are smaller than 1 kB and are probably Git LFS placeholders:
$placeholders
Fetch the real files before building the packages."
    fi
    mkdir -p "$APPDIR/usr/data"
    cp -a "$(dirname "$index")/." "$APPDIR/usr/data/"
    du -sh "$APPDIR/usr/data" | awk '{print "Bundling " $1 " of nuclear data from '"$NUCLEAR_DATA"'"}'
fi

TOOLS_DIR="$BUILD_DIR/tools"
mkdir -p "$TOOLS_DIR"
fetch_tool() {
    local file="$TOOLS_DIR/$1"
    if [ ! -f "$file" ] || ! echo "$3  $file" | sha256sum -c --status - 2>/dev/null; then
        echo "Downloading $1"
        curl -fsSL --retry 3 -o "$file.part" "$2"
        echo "$3  $file.part" | sha256sum -c --status - || { rm -f "$file.part"; die "checksum of $1 does not match; refusing to use it."; }
        mv "$file.part" "$file"
    fi
    chmod +x "$file"
}
fetch_tool linuxdeploy-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20250213-2/linuxdeploy-x86_64.AppImage \
    4648f278ab3ef31f819e67c30d50f462640e5365a77637d7e6f2ad9fd0b4522a
fetch_tool linuxdeploy-plugin-qt-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage \
    15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724
if want appimage; then
    fetch_tool appimagetool-x86_64.AppImage \
        https://github.com/AppImage/appimagetool/releases/download/1.9.0/appimagetool-x86_64.AppImage \
        46fdd785094c7f6e545b61afcfb0f3d98d8eab243f644b4b17698c01d06083d1
fi

step "Bundle Qt, HDF5 and the other libraries with linuxdeploy"
export APPIMAGE_EXTRACT_AND_RUN=1
export PATH="$TOOLS_DIR:$PATH"
export QMAKE
export NO_STRIP=1
export LD_LIBRARY_PATH="$QT_LIBDIR${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
EXTRA_PLATFORMS="libqoffscreen.so"
for p in libqwayland-generic.so libqwayland-egl.so; do
    [ -f "$QT_PLUGINDIR/platforms/$p" ] && EXTRA_PLATFORMS="$EXTRA_PLATFORMS;$p"
done
export EXTRA_PLATFORM_PLUGINS="$EXTRA_PLATFORMS"
"$TOOLS_DIR/linuxdeploy-x86_64.AppImage" --appdir "$APPDIR" \
    --executable "$APPDIR/usr/bin/keff" \
    --desktop-file "$APPDIR/usr/share/applications/keff.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/256x256/apps/keff.png" --icon-filename keff \
    --plugin qt

ln -sf usr/share/icons/hicolor/256x256/apps/keff.png "$APPDIR/keff.png"

if [ "$(printf '%s\n6.5.0\n' "$QT_VERSION" | sort -V | head -n1)" = "6.5.0" ] && [ ! -e "$APPDIR/usr/lib/libxcb-cursor.so.0" ]; then
    die "Qt $QT_VERSION needs libxcb-cursor, which was not found on this machine and so was not bundled.
Install it (Debian/Ubuntu: libxcb-cursor0, Fedora: xcb-util-cursor) and run the script again."
fi

cat > "$APPDIR/usr/bin/qt.conf" <<'EOF'
[Paths]
Prefix = ..
Plugins = plugins
EOF

mkdir -p "$OUT_DIR"
if want appimage; then
    step "Build the AppImage"
    ARCH=x86_64 "$TOOLS_DIR/appimagetool-x86_64.AppImage" --no-appstream "$APPDIR" "$OUT_DIR/KEFF-$VERSION-x86_64.AppImage"
fi
if want deb; then
    step "Build the .deb"
    "$ROOT/packaging/linux/make_deb.sh" "$APPDIR" "$OUT_DIR" "$VERSION"
fi
if want rpm; then
    step "Build the .rpm"
    "$ROOT/packaging/linux/make_rpm.sh" "$APPDIR" "$OUT_DIR" "$VERSION"
fi

step "Done"
ls -lh "$OUT_DIR"
