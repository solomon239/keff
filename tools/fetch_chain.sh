#!/usr/bin/env bash
set -e
dest="${1:-$HOME/keff_data}"
mkdir -p "$dest"
work="$(mktemp -d)"
cd "$work"
git clone -q --filter=blob:none --no-checkout --depth 1 https://github.com/openmc-dev/data.git data
cd data
git sparse-checkout init --no-cone >/dev/null 2>&1
git sparse-checkout set depletion/chain_endfb71_thermal.xml
git checkout -q HEAD
cp depletion/chain_endfb71_thermal.xml "$dest/chain_endfb71.xml"
echo "Full decay chain (ENDF/B-VII.1, about 27 MB): $dest/chain_endfb71.xml"
echo "Set the environment variable KEFF_CHAIN to this file, or choose it in Settings."
