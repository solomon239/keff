#!/usr/bin/env bash
set -u
secs="${1:?seconds}"; shift
[ $# -gt 0 ] || { echo "usage: $0 <seconds> <command...>" >&2; exit 2; }
command -v xvfb-run >/dev/null || { echo "xvfb-run is required." >&2; exit 2; }

home="$(mktemp -d)"
trap 'rm -rf "$home"' EXIT
export HOME="$home" XDG_RUNTIME_DIR="$home/run"
mkdir -m 700 "$XDG_RUNTIME_DIR"
unset LD_LIBRARY_PATH QT_PLUGIN_PATH QT_QPA_PLATFORM

xvfb-run -a -s "-screen 0 1280x800x24" timeout "$secs" "$@"
status=$?

crash="$(find "$home" -name 'crash-*.log' | head -n1)"
if [ -n "$crash" ]; then
    echo "FAIL: KEFF wrote a crash report:"; cat "$crash"; exit 1
fi
if [ "$status" -eq 124 ]; then
    echo "OK: KEFF was still running after ${secs} s."; exit 0
fi
echo "FAIL: KEFF exited with status $status before ${secs} s."; exit 1
