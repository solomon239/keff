#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VERSION="$(sed -nE 's/^project\(KEFF VERSION ([0-9.]+).*/\1/p' "$ROOT/CMakeLists.txt")"
[ -n "$VERSION" ] || { echo "Could not read the version from CMakeLists.txt" >&2; exit 1; }

ARCH="$(uname -m)"
QT_PREFIX="${QT_ROOT_DIR:-}"
DATA_DIR=""
EDITION="gamma"
SIGN_IDENTITY="${KEFF_SIGN_IDENTITY:-}"
NOTARIZE=0
RUN_TESTS=1
USE_OPENMP=1
OMP_PREFIX_OVERRIDE=""
DATA_MOVE=0
DEPLOYMENT_TARGET="12.0"
HDF5_VERSION="1.14.5"
OCCT_VERSION="8.0.1"
OCCT_TAG="V8_0_1"
LLVM_VERSION="20.1.8"

usage() {
    cat <<'USAGE'
Usage: ./build_macos.sh --arch <arm64|x86_64> --qt <Qt prefix> [options]

  --edition <gamma|alpha|both>  gamma: without nuclear data (default); alpha: with nuclear data
  --data <folder>               folder containing cross_sections.xml (required for alpha)
  --sign-identity <identity>    Developer ID Application identity; otherwise ad hoc signing
  --notarize                    requires APPLE_ID, APPLE_TEAM_ID and APPLE_APP_PASSWORD
  --skip-tests                  do not run the portable tests
  --data-move                   move the data into the bundle instead of copying it
  --no-openmp                   single-threaded build
  --omp-prefix <folder>         use an existing libomp installation
USAGE
    exit "${1:-0}"
}
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="$2"; shift 2 ;;
        --qt) QT_PREFIX="$2"; shift 2 ;;
        --data) DATA_DIR="$2"; shift 2 ;;
        --edition) EDITION="$2"; shift 2 ;;
        --sign-identity) SIGN_IDENTITY="$2"; shift 2 ;;
        --notarize) NOTARIZE=1; shift ;;
        --skip-tests) RUN_TESTS=0; shift ;;
        --data-move) DATA_MOVE=1; shift ;;
        --no-openmp) USE_OPENMP=0; shift ;;
        --omp-prefix) OMP_PREFIX_OVERRIDE="$2"; shift 2 ;;
        -h|--help) usage 0 ;;
        *) echo "Unknown option: $1" >&2; usage 1 ;;
    esac
done

[ "$(uname -s)" = "Darwin" ] || { echo "This script must run on macOS." >&2; exit 1; }
case "$ARCH" in arm64|x86_64) ;; *) echo "--arch must be arm64 or x86_64" >&2; exit 1 ;; esac
case "$EDITION" in gamma|alpha|both) ;; *) echo "--edition must be gamma, alpha or both" >&2; exit 1 ;; esac
if [ "$EDITION" != "gamma" ] && [ -z "$DATA_DIR" ]; then
    echo "The alpha edition bundles nuclear data: pass --data <folder containing cross_sections.xml>." >&2; exit 1
fi
if [ -z "$QT_PREFIX" ]; then
    if command -v brew >/dev/null 2>&1 && brew --prefix qt >/dev/null 2>&1; then QT_PREFIX="$(brew --prefix qt)"; fi
fi
[ -x "$QT_PREFIX/bin/macdeployqt" ] || { echo "Qt not found. Pass --qt <Qt prefix>, e.g. ~/Qt/6.7.3/macos (it contains bin/macdeployqt)." >&2; exit 1; }
command -v cmake >/dev/null || { echo "cmake is required (brew install cmake)." >&2; exit 1; }
if [ "$NOTARIZE" = 1 ]; then
    [ -n "$SIGN_IDENTITY" ] || { echo "--notarize needs --sign-identity (a Developer ID Application certificate)." >&2; exit 1; }
    : "${APPLE_ID:?APPLE_ID is required for notarization}" "${APPLE_TEAM_ID:?APPLE_TEAM_ID is required}" "${APPLE_APP_PASSWORD:?APPLE_APP_PASSWORD is required}"
fi

GENERATOR="Unix Makefiles"; command -v ninja >/dev/null 2>&1 && GENERATOR="Ninja"
JOBS="$(sysctl -n hw.ncpu)"
WORK="$ROOT/build/macos-$ARCH"
DEPS="$WORK/deps"
DIST="$ROOT/macos-dist"
mkdir -p "$WORK" "$DEPS" "$DIST"

export MACOSX_DEPLOYMENT_TARGET="$DEPLOYMENT_TARGET"
OSX_FLAGS=(-DCMAKE_OSX_ARCHITECTURES="$ARCH" -DCMAKE_OSX_DEPLOYMENT_TARGET="$DEPLOYMENT_TARGET")

step() { printf '\n==> %s\n' "$*"; }
fetch() {
    [ -s "$2" ] && return 0
    curl -fL --retry 4 --retry-delay 3 -o "$2.part" "$1" && mv "$2.part" "$2"
}

HDF5_PREFIX="$DEPS/hdf5-$HDF5_VERSION"
if [ ! -f "$HDF5_PREFIX/.done" ]; then
    step "Building HDF5 $HDF5_VERSION (static, $ARCH, macOS >= $DEPLOYMENT_TARGET)"
    rm -rf "$DEPS/hdf5-src" "$HDF5_PREFIX"
    mkdir -p "$DEPS/hdf5-src"
    fetch "https://github.com/HDFGroup/hdf5/archive/refs/tags/hdf5_$HDF5_VERSION.tar.gz" "$DEPS/hdf5.tar.gz"
    tar -xzf "$DEPS/hdf5.tar.gz" -C "$DEPS/hdf5-src" --strip-components=1
    [ -f "$DEPS/hdf5-src/CMakeLists.txt" ] || { echo "The HDF5 source archive has no CMakeLists.txt." >&2; exit 1; }
    cmake -S "$DEPS/hdf5-src" -B "$DEPS/hdf5-build" -G "$GENERATOR" -DCMAKE_BUILD_TYPE=Release \
        "${OSX_FLAGS[@]}" -DCMAKE_INSTALL_PREFIX="$HDF5_PREFIX" -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON -DBUILD_TESTING=OFF \
        -DHDF5_BUILD_EXAMPLES=OFF -DHDF5_BUILD_TOOLS=OFF -DHDF5_BUILD_UTILS=OFF -DHDF5_BUILD_HL_LIB=OFF \
        -DHDF5_BUILD_CPP_LIB=OFF -DHDF5_BUILD_FORTRAN=OFF -DHDF5_BUILD_JAVA=OFF \
        -DHDF5_ENABLE_Z_LIB_SUPPORT=ON -DHDF5_ENABLE_SZIP_SUPPORT=OFF -DHDF5_ENABLE_PARALLEL=OFF
    cmake --build "$DEPS/hdf5-build" -j "$JOBS"
    cmake --install "$DEPS/hdf5-build"
    rm -rf "$DEPS/hdf5-src" "$DEPS/hdf5-build" "$DEPS/hdf5.tar.gz"
    touch "$HDF5_PREFIX/.done"
fi
HDF5_CONFIG="$(find "$HDF5_PREFIX" -name hdf5-config.cmake | head -n 1)"
[ -n "$HDF5_CONFIG" ] || { echo "HDF5 was built but hdf5-config.cmake was not found." >&2; exit 1; }

OCCT_PREFIX="$DEPS/occt-$OCCT_VERSION"
if [ ! -f "$OCCT_PREFIX/.done" ]; then
    step "Building OpenCASCADE $OCCT_VERSION ($ARCH, macOS >= $DEPLOYMENT_TARGET); the first build takes a while"
    rm -rf "$DEPS/occt-src" "$DEPS/occt-build" "$OCCT_PREFIX"
    mkdir -p "$DEPS/occt-src"
    fetch "https://github.com/Open-Cascade-SAS/OCCT/archive/refs/tags/$OCCT_TAG.tar.gz" "$DEPS/occt.tar.gz"
    tar -xzf "$DEPS/occt.tar.gz" -C "$DEPS/occt-src" --strip-components=1
    cmake -S "$DEPS/occt-src" -B "$DEPS/occt-build" -G "$GENERATOR" -DCMAKE_BUILD_TYPE=Release \
        "${OSX_FLAGS[@]}" -DCMAKE_INSTALL_PREFIX="$OCCT_PREFIX" -DINSTALL_DIR_LAYOUT=Unix -DBUILD_LIBRARY_TYPE=Shared \
        -DBUILD_MODULE_Visualization=OFF -DBUILD_MODULE_Draw=OFF -DBUILD_DOC_Overview=OFF -DBUILD_RESOURCES=OFF \
        -DUSE_FREETYPE=OFF -DUSE_FREEIMAGE=OFF -DUSE_TBB=OFF -DUSE_RAPIDJSON=OFF -DUSE_DRACO=OFF -DUSE_FFMPEG=OFF \
        -DUSE_TK=OFF -DUSE_OPENGL=OFF -DUSE_GLES2=OFF -DUSE_XLIB=OFF
    cmake --build "$DEPS/occt-build" -j "$JOBS"
    cmake --install "$DEPS/occt-build"
    cp "$DEPS/occt-src/LICENSE_LGPL_21.txt" "$DEPS/occt-src/OCCT_LGPL_EXCEPTION.txt" "$OCCT_PREFIX/"
    rm -rf "$DEPS/occt-src" "$DEPS/occt-build" "$DEPS/occt.tar.gz"
    touch "$OCCT_PREFIX/.done"
fi
OCCT_CONFIG="$(find "$OCCT_PREFIX" -name OpenCASCADEConfig.cmake | head -n 1)"
[ -n "$OCCT_CONFIG" ] || { echo "OpenCASCADE was built but OpenCASCADEConfig.cmake was not found." >&2; exit 1; }

OMP_FLAGS=()
OMP_PREFIX="$DEPS/libomp-$LLVM_VERSION"
if [ "$USE_OPENMP" = 1 ]; then
    if [ -n "$OMP_PREFIX_OVERRIDE" ]; then
        OMP_PREFIX="$OMP_PREFIX_OVERRIDE"
    elif [ ! -f "$OMP_PREFIX/.done" ]; then
        step "Building libomp $LLVM_VERSION ($ARCH, macOS >= $DEPLOYMENT_TARGET)"
        rm -rf "$DEPS/llvm-src" "$OMP_PREFIX"
        mkdir -p "$DEPS/llvm-src"
        fetch "https://github.com/llvm/llvm-project/releases/download/llvmorg-$LLVM_VERSION/llvm-project-$LLVM_VERSION.src.tar.xz" "$DEPS/llvm.tar.xz"
        tar -xJf "$DEPS/llvm.tar.xz" -C "$DEPS/llvm-src" --strip-components=1
        OMP_ARCH="x86_64"; [ "$ARCH" = "arm64" ] && OMP_ARCH="aarch64"
        cmake -S "$DEPS/llvm-src/openmp" -B "$DEPS/omp-build" -G "$GENERATOR" -DCMAKE_BUILD_TYPE=Release \
            "${OSX_FLAGS[@]}" -DCMAKE_INSTALL_PREFIX="$OMP_PREFIX" -DLIBOMP_ARCH="$OMP_ARCH" \
            -DLIBOMP_ENABLE_SHARED=ON -DLIBOMP_INSTALL_ALIASES=OFF -DLIBOMP_USE_HWLOC=OFF \
            -DOPENMP_ENABLE_LIBOMPTARGET=OFF -DOPENMP_ENABLE_OMPT_TOOLS=OFF
        cmake --build "$DEPS/omp-build" -j "$JOBS"
        cmake --install "$DEPS/omp-build"
        rm -rf "$DEPS/llvm-src" "$DEPS/omp-build" "$DEPS/llvm.tar.xz"
        touch "$OMP_PREFIX/.done"
    fi
    OMP_FLAGS=(-DOpenMP_CXX_FLAGS="-Xclang -fopenmp -I$OMP_PREFIX/include" -DOpenMP_CXX_LIB_NAMES=omp
               -DOpenMP_omp_LIBRARY="$OMP_PREFIX/lib/libomp.dylib")
fi

step "Configuring KEFF $VERSION ($ARCH)"
cmake -S "$ROOT" -B "$WORK/app" -G "$GENERATOR" -DCMAKE_BUILD_TYPE=Release "${OSX_FLAGS[@]}" \
    -DCMAKE_PREFIX_PATH="$QT_PREFIX;$HDF5_PREFIX;$OCCT_PREFIX" -DHDF5_DIR="$(dirname "$HDF5_CONFIG")" \
    -DOpenCASCADE_DIR="$(dirname "$OCCT_CONFIG")" \
    -DHDF5_USE_STATIC_LIBRARIES=ON ${OMP_FLAGS[@]+"${OMP_FLAGS[@]}"}

step "Building the application and the portable tests"
cmake --build "$WORK/app" -j "$JOBS" --target keff geometry_test model_test reactor_test import_test

if [ "$RUN_TESTS" = 1 ]; then
    if [ "$ARCH" = "$(uname -m)" ] || arch -"$ARCH" /usr/bin/true 2>/dev/null; then
        step "Running the portable tests"
        RUN=(); [ "$ARCH" != "$(uname -m)" ] && RUN=(arch -"$ARCH")
        ${RUN[@]+"${RUN[@]}"} "$WORK/app/geometry_test"
        ${RUN[@]+"${RUN[@]}"} "$WORK/app/model_test"
        QT_QPA_PLATFORM=offscreen ${RUN[@]+"${RUN[@]}"} "$WORK/app/import_test"
        QT_QPA_PLATFORM=offscreen ${RUN[@]+"${RUN[@]}"} "$WORK/app/reactor_test"
    else
        echo "Skipping the tests: this Mac cannot run $ARCH binaries."
    fi
fi

STAGE="$WORK/stage"
APP_BASE="$STAGE/KEFF.app"
step "Collecting the application bundle"
rm -rf "$STAGE"; mkdir -p "$STAGE"
cp -R "$WORK/app/KEFF.app" "$APP_BASE"
EXE="$APP_BASE/Contents/MacOS/KEFF"
mkdir -p "$APP_BASE/Contents/Frameworks" "$APP_BASE/Contents/Resources"
if [ "$USE_OPENMP" = 1 ]; then cp "$OMP_PREFIX/lib/libomp.dylib" "$APP_BASE/Contents/Frameworks/libomp.dylib"; fi
cp "$ROOT/THIRD_PARTY_NOTICES.md" "$APP_BASE/Contents/Resources/"
cp "$ROOT/installer/license.txt" "$APP_BASE/Contents/Resources/LICENSE.txt"

occt_needed() { otool -L "$1" | tail -n +2 | awk '{print $1}' | sed -nE 's#^@rpath/(libTK[^/]+\.dylib)$#\1#p'; }
QUEUE=("$EXE")
while [ "${#QUEUE[@]}" -gt 0 ]; do
    current="${QUEUE[0]}"; QUEUE=("${QUEUE[@]:1}")
    for lib in $(occt_needed "$current"); do
        dest="$APP_BASE/Contents/Frameworks/$lib"
        [ -f "$dest" ] && continue
        cp -L "$OCCT_PREFIX/lib/$lib" "$dest"
        chmod u+w "$dest"
        QUEUE+=("$dest")
    done
done
[ -n "$(occt_needed "$EXE")" ] || { echo "OpenCASCADE was not linked." >&2; exit 1; }
cp "$OCCT_PREFIX/LICENSE_LGPL_21.txt" "$OCCT_PREFIX/OCCT_LGPL_EXCEPTION.txt" "$APP_BASE/Contents/Resources/"

DEPLOY_ARGS=(-always-overwrite "-libpath=$OCCT_PREFIX/lib")
if [ "$USE_OPENMP" = 1 ]; then DEPLOY_ARGS+=("-libpath=$OMP_PREFIX/lib"); fi
"$QT_PREFIX/bin/macdeployqt" "$APP_BASE" "${DEPLOY_ARGS[@]}"

while read -r rp; do
    case "$rp" in @*) ;; *) install_name_tool -delete_rpath "$rp" "$EXE" ;; esac
done < <(otool -l "$EXE" | awk '/cmd LC_RPATH/{f=1} f&&/ path /{print $2; f=0}')
otool -l "$EXE" | grep -q "@executable_path/../Frameworks" || install_name_tool -add_rpath "@executable_path/../Frameworks" "$EXE"

step "Removing the other architecture from the bundle"
while IFS= read -r -d '' f; do
    archs="$(lipo -archs "$f" 2>/dev/null || true)"
    case "$archs" in
        *" "*) lipo "$f" -thin "$ARCH" -output "$f.thin" && mv "$f.thin" "$f" ;;
    esac
done < <(find "$APP_BASE" -type f -print0)

[ "$(lipo -archs "$EXE")" = "$ARCH" ] || { echo "The executable is not $ARCH only: $(lipo -archs "$EXE")" >&2; exit 1; }
BAD=0
while IFS= read -r -d '' f; do
    lipo -archs "$f" >/dev/null 2>&1 || continue
    bad="$(otool -L "$f" | tail -n +2 | awk '{print $1}' | grep -vE '^(/usr/lib/|/System/Library/|@rpath/|@executable_path/|@loader_path/)' || true)"
    if [ -n "$bad" ]; then echo "External reference in $f:"; echo "$bad"; BAD=1; fi
done < <(find "$APP_BASE/Contents" -type f \( -perm -u+x -o -name '*.dylib' -o -name '*.so' \) -print0)
[ "$BAD" = 0 ] || { echo "The bundle references libraries outside itself; it would not run on other Macs." >&2; exit 1; }
if [ "$USE_OPENMP" = 1 ]; then
    otool -L "$EXE" | grep -q libomp || { echo "OpenMP was not linked; refusing to build a single-threaded app (use --no-openmp to allow)." >&2; exit 1; }
fi

prepare_data() {
    local index
    index="$(find "$DATA_DIR" -maxdepth 2 -name cross_sections.xml | head -n 1)"
    [ -n "$index" ] || { echo "No cross_sections.xml was found in $DATA_DIR." >&2; exit 1; }
    DATA_ROOT="$(dirname "$index")"
    local small
    small="$(find "$DATA_ROOT" -name '*.h5' -size -1024c | head -n 10)"
    if [ -n "$small" ]; then
        echo "Some data files are smaller than 1 kB and are probably Git LFS placeholders:" >&2
        echo "$small" >&2
        exit 1
    fi
    echo "Bundling $(du -sm "$DATA_ROOT" | awk '{print $1}') MB of nuclear data from $DATA_ROOT"
}

sign_bundle() {
    local app="$1" id="-" opts="--force"
    if [ -n "$SIGN_IDENTITY" ]; then id="$SIGN_IDENTITY"; opts="--force --options runtime --timestamp"; fi
    # shellcheck disable=SC2086
    find "$app/Contents" \( -name '*.dylib' -o -name '*.so' \) -type f -print0 | xargs -0 -n 1 -P 4 codesign $opts --sign "$id"
    # shellcheck disable=SC2086
    find "$app/Contents/Frameworks" -maxdepth 1 -name '*.framework' -print0 | xargs -0 -n 1 codesign $opts --sign "$id"
    # shellcheck disable=SC2086
    codesign $opts --sign "$id" "$app"
    codesign --verify --strict "$app"
}

make_dmg() {
    local label="$1" with_data="$2"
    local name="KEFF-$VERSION-$label-macOS-$ARCH"
    local dmgdir="$WORK/dmg-$label" dmg="$DIST/$name.dmg"
    step "Packaging $name.dmg"
    rm -rf "$dmgdir" "$dmg"; mkdir -p "$dmgdir"
    if ! cp -Rc "$APP_BASE" "$dmgdir/KEFF.app" 2>/dev/null; then
        rm -rf "$dmgdir/KEFF.app"; cp -R "$APP_BASE" "$dmgdir/KEFF.app"
    fi
    if [ "$with_data" = 1 ]; then
        prepare_data
        if [ "$DATA_MOVE" = 1 ]; then
            mv "$DATA_ROOT" "$dmgdir/KEFF.app/Contents/Resources/data"
        else
            mkdir -p "$dmgdir/KEFF.app/Contents/Resources/data"
            (cd "$DATA_ROOT" && tar -cf - .) | (cd "$dmgdir/KEFF.app/Contents/Resources/data" && tar -xf -)
        fi
    fi
    sign_bundle "$dmgdir/KEFF.app"
    ln -s /Applications "$dmgdir/Applications"
    cp "$ROOT/installer/license.txt" "$dmgdir/LICENSE.txt"
    cp "$ROOT/THIRD_PARTY_NOTICES.md" "$dmgdir/THIRD_PARTY_NOTICES.md"
    local try
    for try in 1 2 3; do
        hdiutil create -volname "KEFF $VERSION" -srcfolder "$dmgdir" -ov -format UDZO -imagekey zlib-level=6 "$dmg" && break
        [ "$try" = 3 ] && { echo "hdiutil failed." >&2; exit 1; }
        sleep 5
    done
    rm -rf "$dmgdir"
    if [ -n "$SIGN_IDENTITY" ]; then codesign --force --timestamp --sign "$SIGN_IDENTITY" "$dmg"; fi
    if [ "$NOTARIZE" = 1 ]; then
        step "Notarizing $name.dmg (this can take several minutes)"
        xcrun notarytool submit "$dmg" --apple-id "$APPLE_ID" --team-id "$APPLE_TEAM_ID" --password "$APPLE_APP_PASSWORD" --wait
        xcrun stapler staple "$dmg"
    fi
    echo "Created $dmg ($(du -h "$dmg" | awk '{print $1}'))"
}

if [ "$EDITION" = "gamma" ] || [ "$EDITION" = "both" ]; then make_dmg Gamma 0; fi
if [ "$EDITION" = "alpha" ] || [ "$EDITION" = "both" ]; then make_dmg Alpha 1; fi

step "Done. Installers are in $DIST"
ls -lh "$DIST"/*.dmg
