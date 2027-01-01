die() { echo "error: $*" >&2; exit 1; }

stage_system_tree() {
    local appdir="$1" dest="$2"
    rm -rf "$dest"
    mkdir -p "$dest/opt" "$dest/usr/bin"
    cp -al "$appdir/usr" "$dest/opt/keff" 2>/dev/null || { rm -rf "$dest/opt/keff"; cp -a "$appdir/usr" "$dest/opt/keff"; }
    rm -rf "$dest/opt/keff/share"
    cp -al "$appdir/usr/share" "$dest/usr/share" 2>/dev/null || { rm -rf "$dest/usr/share"; cp -a "$appdir/usr/share" "$dest/usr/share"; }
    ln -s ../../opt/keff/bin/keff "$dest/usr/bin/keff"
    local d
    for d in "$dest"/usr/share/doc/*; do
        [ -d "$d" ] || continue
        [ "$(basename "$d")" = "keff" ] && continue
        mkdir -p "$dest/usr/share/doc/keff/third-party"
        mv "$d" "$dest/usr/share/doc/keff/third-party/"
    done
    find "$dest/usr/share" -type d -empty -delete
    find "$dest" -type d -exec chmod 755 {} +
    find "$dest" -type f -perm /111 -exec chmod 755 {} +
    find "$dest" -type f ! -perm /111 -exec chmod 644 {} +
}

is_elf() { [ "$(head -c4 "$1" 2>/dev/null | tail -c3)" = "ELF" ]; }

elf_files() {
    find "$1" -type f | while read -r f; do if is_elf "$f"; then echo "$f"; fi; done
}

external_sonames() {
    local root="$1" f provided needed
    provided="$(elf_files "$root" | while read -r f; do readelf -d "$f" 2>/dev/null | sed -n 's/.*Library soname: \[\(.*\)\].*/\1/p'; done | sort -u)"
    needed="$(elf_files "$root" | while read -r f; do readelf -d "$f" 2>/dev/null | sed -n 's/.*Shared library: \[\(.*\)\].*/\1/p'; done | sort -u)"
    comm -23 <(echo "$needed") <(echo "$provided") |
        grep -v -E '^(libc\.so\.6|libm\.so\.6|libdl\.so\.2|libpthread\.so\.0|librt\.so\.1|libutil\.so\.1|libresolv\.so\.2|libanl\.so\.1|ld-linux-x86-64\.so\.2)$' || true
}

glibc_minimum() {
    elf_files "$1" | while read -r f; do objdump -T "$f" 2>/dev/null | grep -o 'GLIBC_[0-9][0-9.]*' || true; done |
        sed 's/GLIBC_//' | sort -uV | tail -n1
}

deb_package_for() {
    case "$1" in
        libGL.so.1)         echo "libgl1" ;;
        libEGL.so.1)        echo "libegl1" ;;
        libGLX.so.0)        echo "libglx0" ;;
        libOpenGL.so.0)     echo "libopengl0" ;;
        libGLdispatch.so.0) echo "libglvnd0" ;;
        libfontconfig.so.1) echo "libfontconfig1" ;;
        libfreetype.so.6)   echo "libfreetype6" ;;
        libharfbuzz.so.0)   echo "libharfbuzz0b" ;;
        libX11.so.6)        echo "libx11-6" ;;
        libX11-xcb.so.1)    echo "libx11-xcb1" ;;
        libxcb.so.1)        echo "libxcb1" ;;
        libxcb-cursor.so.0) echo "libxcb-cursor0" ;;
        libxkbcommon.so.0)  echo "libxkbcommon0" ;;
        libxkbcommon-x11.so.0) echo "libxkbcommon-x11-0" ;;
        libglib-2.0.so.0|libgobject-2.0.so.0|libgio-2.0.so.0|libgmodule-2.0.so.0)
                            echo "libglib2.0-0t64 | libglib2.0-0" ;;
        libdbus-1.so.3)     echo "libdbus-1-3" ;;
        libstdc++.so.6)     echo "libstdc++6" ;;
        libgcc_s.so.1)      echo "libgcc-s1" ;;
        libz.so.1)          echo "zlib1g" ;;
        libpng16.so.16)     echo "libpng16-16t64 | libpng16-16" ;;
        libdrm.so.2)        echo "libdrm2" ;;
        libgbm.so.1)        echo "libgbm1" ;;
        libexpat.so.1)      echo "libexpat1" ;;
        libuuid.so.1)       echo "libuuid1" ;;
        libpcre2-8.so.0)    echo "libpcre2-8-0" ;;
        libselinux.so.1)    echo "libselinux1" ;;
        libmount.so.1)      echo "libmount1" ;;
        libblkid.so.1)      echo "libblkid1" ;;
        libsystemd.so.0)    echo "libsystemd0" ;;
        libICE.so.6)        echo "libice6" ;;
        libSM.so.6)         echo "libsm6" ;;
        libcom_err.so.2)    echo "libcom-err2" ;;
        libgmp.so.10)       echo "libgmp10" ;;
        libgpg-error.so.0)  echo "libgpg-error0" ;;
        libwayland-client.so.0) echo "libwayland-client0" ;;
        libwayland-cursor.so.0) echo "libwayland-cursor0" ;;
        libwayland-egl.so.1)    echo "libwayland-egl1" ;;
        libwayland-server.so.0) echo "libwayland-server0" ;;
        *)                  echo "" ;;
    esac
}
