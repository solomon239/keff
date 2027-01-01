#!/usr/bin/env bash
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$HERE/common.sh"

APPDIR="$(realpath "${1:?appdir}")"; OUT="$(realpath -m "${2:?output dir}")"; VERSION="${3:?version}"
command -v dpkg-deb >/dev/null || die "dpkg-deb is required."
command -v objdump  >/dev/null || die "objdump (binutils) is required."

WORK="$(mktemp -d -p "$(dirname "$APPDIR")" .pkgwork.XXXXXX)"; trap 'rm -rf "$WORK"' EXIT
PKG="$WORK/pkg"
stage_system_tree "$APPDIR" "$PKG"

install -m 644 "$PKG/usr/share/doc/keff/LICENSE.txt" "$PKG/usr/share/doc/keff/copyright"

glibc="$(glibc_minimum "$PKG/opt/keff")"
depends=("libc6 (>= ${glibc:-2.31})")
while read -r soname; do
    [ -n "$soname" ] || continue
    pkg="$(deb_package_for "$soname")"
    if [ -z "$pkg" ]; then
        echo "warning: no Debian package is known for $soname; add it to deb_package_for in common.sh." >&2
        continue
    fi
    depends+=("$pkg")
done < <(external_sonames "$PKG/opt/keff")
DEPENDS="$(printf '%s\n' "${depends[@]}" | sort -u | paste -sd, - | sed 's/,/, /g')"

mkdir -p "$PKG/DEBIAN"
SIZE_KB="$(du -sk --exclude=DEBIAN "$PKG" | cut -f1)"
cat > "$PKG/DEBIAN/control" <<CONTROL
Package: keff
Version: $VERSION
Architecture: amd64
Maintainer: ${KEFF_MAINTAINER:-Solomon Lim}
Installed-Size: $SIZE_KB
Depends: $DEPENDS
Section: science
Priority: optional
Homepage: https://keff-official.web.app
Description: Nuclear Monte Carlo transport code with a graphical model interface
 KEFF is a nuclear Monte Carlo transport code for neutrons, photons and charged
 particles. It combines a CAD-style geometry editor, a material editor, a
 continuous-energy transport engine, a results viewer, guided tutorials and an
 interactive cutaway model of an integral pressurized water reactor.
 .
 The program reads nuclear cross-section libraries in the OpenMC HDF5 format,
 which are obtained separately. Qt and HDF5 are included in the package, in
 /opt/keff.
CONTROL

(cd "$PKG" && find . -type f ! -path './DEBIAN/*' -printf '%P\0' | sort -z | xargs -0 md5sum > DEBIAN/md5sums)

mkdir -p "$OUT"
THREADS=""; dpkg-deb --help 2>&1 | grep -q -- --threads-max && THREADS="--threads-max=0"
dpkg-deb --root-owner-group -Zxz -z6 $THREADS --build "$PKG" "$OUT/keff_${VERSION}_amd64.deb"
