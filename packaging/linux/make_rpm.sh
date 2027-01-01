#!/usr/bin/env bash
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$HERE/common.sh"

APPDIR="$(realpath "${1:?appdir}")"; OUT="$(realpath -m "${2:?output dir}")"; VERSION="${3:?version}"
command -v rpmbuild >/dev/null || die "rpmbuild is required (Fedora: rpm-build, Debian/Ubuntu: rpm)."

WORK="$(mktemp -d -p "$(dirname "$APPDIR")" .pkgwork.XXXXXX)"; trap 'rm -rf "$WORK"' EXIT
STAGE="$WORK/stage"
stage_system_tree "$APPDIR" "$STAGE"

BUNDLED="$(elf_files "$STAGE/opt/keff" | while read -r f; do
    readelf -d "$f" 2>/dev/null | sed -n 's/.*Library soname: \[\(.*\)\].*/\1/p'
done | sort -u | sed -e 's/[.+]/[&]/g' | paste -sd'|' -)"
[ -n "$BUNDLED" ] || die "no bundled libraries were found in $STAGE/opt/keff."

PACKAGER="${KEFF_MAINTAINER:-Solomon Lim}"
CHANGELOG_DATE="$(LC_ALL=C date -u -d "@${SOURCE_DATE_EPOCH:-$(date +%s)}" '+%a %b %d %Y')"
SPEC="$WORK/keff.spec"
sed -e "s|@VERSION@|$VERSION|g" -e "s|@PACKAGER@|$PACKAGER|g" \
    -e "s|@CHANGELOG_DATE@|$CHANGELOG_DATE|g" \
    -e "s#@BUNDLED_REGEX@#${BUNDLED}#" "$HERE/keff.spec.in" > "$SPEC"

mkdir -p "$OUT" "$WORK/top"
rpmbuild -bb --target x86_64 --quiet \
    --define "_topdir $WORK/top" \
    --define "_rpmdir $OUT" \
    --define "keff_stage $STAGE" \
    "$SPEC"
echo "Built $OUT/keff-$VERSION-1.x86_64.rpm"
