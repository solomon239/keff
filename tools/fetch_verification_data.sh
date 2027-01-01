#!/usr/bin/env bash
set -e
dest="${1:-/tmp/nd/verification}"
mkdir -p "$(dirname "$dest")"
rm -rf "$dest"
git clone -q --filter=blob:none --no-checkout --depth 1 https://github.com/openmc-data-storage/ENDF-B-VII.1-NNDC.git "$dest"
cd "$dest"
git sparse-checkout init --no-cone >/dev/null 2>&1
files="h5_files/cross_sections.xml"
for n in Pb204 Pb206 Pb207 Pb208 H1 H2 O16 U234 U235 U238 Be9 B10 B11 Zr90 Zr91 Zr92 Zr94 Zr96 Fe54 Fe56 Fe57 Fe58; do files="$files h5_files/neutron/$n.h5"; done
for n in c_H_in_H2O c_Graphite c_Be c_H_in_ZrH c_H_in_CH2; do files="$files h5_files/neutron/$n.h5"; done
for n in H Be B C O Fe Zr Pb U; do files="$files h5_files/photon/$n.h5"; done
git sparse-checkout set $files
git checkout -q HEAD
du -sh "$dest/h5_files"
cd "$(dirname "$dest")"
rm -rf verification_v80
git clone -q --filter=blob:none --no-checkout --depth 1 https://github.com/openmc-data-storage/ENDF-B-VIII.0-NNDC.git verification_v80
cd verification_v80
git sparse-checkout init --no-cone >/dev/null 2>&1
git sparse-checkout set h5_files/neutron/C12.h5
git checkout -q HEAD
cp h5_files/neutron/C12.h5 "$dest/h5_files/neutron/C12.h5"
cd ..
rm -rf verification_v80
sed -i 's#</cross_sections>#  <library materials="C12" path="neutron/C12.h5" type="neutron" />\n</cross_sections>#' "$dest/h5_files/cross_sections.xml"
