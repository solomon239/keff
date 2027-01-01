#!/usr/bin/env bash
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"

NUCLEAR_DATA=""; QT_DIR="${QT_DIR:-$HOME/Qt/6.7.3/gcc_64}"; OUT="$ROOT/packaging/linux/Output"
BUILD_DIR="$ROOT/build-linux"; FORMATS="appimage,deb,rpm"; EXTRA=(); ONLY=""
while [ $# -gt 0 ]; do
    case "$1" in
        --nuclear-data) NUCLEAR_DATA="${2:?}"; shift 2 ;;
        --qt-dir)       QT_DIR="${2:?}"; shift 2 ;;
        --output-dir)   OUT="$(realpath -m "${2:?}")"; shift 2 ;;
        --build-dir)    BUILD_DIR="$(realpath -m "${2:?}")"; shift 2 ;;
        --formats)      FORMATS="${2:?}"; shift 2 ;;
        --only)         ONLY="${2:?}"; shift 2 ;;
        --run-tests)    EXTRA+=(--run-tests); shift ;;
        *) echo "unknown option: $1" >&2; exit 1 ;;
    esac
done
[ "$ONLY" != "alpha" ] || [ -n "$NUCLEAR_DATA" ] || { echo "error: Alpha needs --nuclear-data." >&2; exit 1; }
[ "$ONLY" = "gamma" ] || [ -n "$NUCLEAR_DATA" ] || { echo "error: --nuclear-data is required for Alpha (use --only gamma to skip it)." >&2; exit 1; }

QT_ARGS=(); [ -d "$QT_DIR" ] && QT_ARGS=(--qt-dir "$QT_DIR")
command -v g++-12 >/dev/null 2>&1 && export CXX="${CXX:-g++-12}"

if [ "$ONLY" != "alpha" ]; then
    echo; echo "######## GAMMA (no nuclear data) ########"
    "$ROOT/build_linux.sh" "${QT_ARGS[@]}" --build-dir "$BUILD_DIR" --formats "$FORMATS" \
        --output-dir "$OUT/gamma" "${EXTRA[@]}"
fi
if [ "$ONLY" != "gamma" ]; then
    [ -d "$NUCLEAR_DATA" ] || { echo "error: $NUCLEAR_DATA is not a folder." >&2; exit 1; }
    need_mb=$(( $(du -sm "$NUCLEAR_DATA" | cut -f1) * 4 + 3000 ))
    mkdir -p "$BUILD_DIR"
    free_mb=$(df -Pm "$BUILD_DIR" | awk 'NR==2{print $4}')
    if [ "$free_mb" -lt "$need_mb" ]; then
        echo "error: Alpha needs about $need_mb MB free (data copied into the AppDir, plus the three packages); $free_mb MB are free." >&2
        exit 1
    fi
    echo; echo "######## ALPHA (with nuclear data) ########"
    REUSE=(); [ "$ONLY" = "alpha" ] || REUSE=(--skip-build)
    "$ROOT/build_linux.sh" "${QT_ARGS[@]}" --build-dir "$BUILD_DIR" "${REUSE[@]}" --formats "$FORMATS" \
        --nuclear-data "$NUCLEAR_DATA" --output-dir "$OUT/alpha"
fi
echo; echo "All requested editions are in $OUT"
