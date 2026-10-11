set -euo pipefail
src="${1:?ENDF/B-VII.1 h5_files directory}"
jeff="${2:?JEFF h5_files directory}"
wmp="${3:?directory with 092238.h5 multipole file}"
out="${4:?output directory}"
here="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$out/neutron"
for f in "$src"/neutron/*.h5; do
  b="$(basename "$f")"
  case "$b" in H1.h5|O16.h5|U235.h5|U238.h5) ;; *) ln -sf "$f" "$out/neutron/$b" ;; esac
done
ln -sfn "$src/photon" "$out/photon"
cp "$src/cross_sections.xml" "$out/cross_sections.xml"
python3 -I "$here/make_synthetic_temperature.py" "$src" "$out" --nuclides H1 O16 U235 U238 --temperatures 600 900 1200
rm -f "$out/neutron/c_H_in_H2O.h5"
cp "$jeff/c_H_in_H2O.h5" "$out/neutron/c_H_in_H2O.h5"
python3 "$here/make_synthetic_0k.py" "$out/neutron/U238.h5" U238 "$wmp/092238.h5"
