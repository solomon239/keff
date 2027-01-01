#!/usr/bin/env bash
set -euo pipefail
dest="${1:-/tmp/nd}"
mkdir -p "$dest"
cd "$dest"
fetch() {
    repo="$1"; dir="$2"; shift 2
    rm -rf "$dir"
    git clone -q --filter=blob:none --no-checkout --depth 1 "https://github.com/openmc-data-storage/$repo.git" "$dir"
    cd "$dir"
    git sparse-checkout init --no-cone >/dev/null 2>&1
    git sparse-checkout set 'h5_files/cross_sections.xml' "$@"
    git checkout -q HEAD
    cd "$dest"
}
paths() {
    prefix="$1"; shift
    for n in "$@"; do printf '%s/%s.h5 ' "$prefix" "$n"; done
}
actinides="U234 U235 U238 Pu239 Pu240 Pu241 Cf252"
light="H1 H2 Li7 Be9 B10 B11 C0 C12 O16 O17 O18 F19 Na23 Al27 Si28 Ca40"
structural="Fe54 Fe56 Fe57 Fe58 Ga69 Ga71 Zr90 Zr91 Zr92 Zr94 Zr96"
thermal="c_H_in_H2O c_Graphite c_Be c_H_in_ZrH c_H_in_CH2"
photon="H Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Ti Cr Mn Fe Ni Cu Ge Kr Zr Ag Xe Ta Au Pb U"
fetch ENDF-B-VII.1-NNDC v71 $(paths h5_files/neutron $actinides $light $structural $thermal) $(paths h5_files/photon $photon)
fetch ENDF-B-VIII.0-NNDC v80 $(paths h5_files/neutron $actinides H1 H2 O16 C0 C12 Ga69 Ga71)
echo "ENDF/B-VII.1: $dest/v71/h5_files"
echo "ENDF/B-VIII.0: $dest/v80/h5_files"
echo "Files of approximately 130 bytes are Git LFS pointers and contain no data."
