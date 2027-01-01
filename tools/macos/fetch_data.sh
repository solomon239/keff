#!/usr/bin/env bash
set -euo pipefail

OUT="${1:-${RUNNER_TEMP:-/tmp}/nuclear-data}"
DL="${RUNNER_TEMP:-/tmp}/data-download"
rm -rf "$OUT" "$DL"; mkdir -p "$OUT" "$DL"

if [ -n "${DATA_RELEASE_TAG:-}" ]; then
    : "${GH_TOKEN:?GH_TOKEN is required}" "${GITHUB_REPOSITORY:?GITHUB_REPOSITORY is required}"
    echo "Downloading the assets of release $DATA_RELEASE_TAG"
    gh release download "$DATA_RELEASE_TAG" --repo "$GITHUB_REPOSITORY" --dir "$DL"
elif [ -n "${DATA_URL:-}" ]; then
    echo "Downloading the archive"
    name="$(basename "${DATA_URL%%\?*}")"; [ -n "$name" ] || name="data.tar"
    curl -fL --retry 4 --retry-delay 3 -o "$DL/$name" "$DATA_URL"
else
    echo "Set DATA_RELEASE_TAG or DATA_URL (workflow inputs data_release_tag / data_url)." >&2
    exit 1
fi

parts=( $(ls "$DL"/*.part-* 2>/dev/null | sort || true) )
if [ "${#parts[@]}" -gt 0 ]; then
    echo "Unpacking ${#parts[@]} archive parts"
    cat "${parts[@]}" | tar -xf - -C "$OUT"
else
    files=( "$DL"/* )
    [ "${#files[@]}" -eq 1 ] || { echo "Expected one archive in the release, found ${#files[@]}: ${files[*]}" >&2; exit 1; }
    echo "Unpacking ${files[0]}"
    tar -xf "${files[0]}" -C "$OUT"
fi
rm -rf "$DL"

index="$(find "$OUT" -maxdepth 3 -name cross_sections.xml | head -n 1)"
[ -n "$index" ] || { echo "cross_sections.xml was not found in the unpacked data." >&2; exit 1; }
dir="$(dirname "$index")"
echo "Nuclear data folder: $dir ($(du -sm "$dir" | awk '{print $1}') MB)"
echo "DATA_DIR=$dir"
[ -z "${GITHUB_OUTPUT:-}" ] || echo "data_dir=$dir" >> "$GITHUB_OUTPUT"
