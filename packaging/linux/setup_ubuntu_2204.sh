#!/usr/bin/env bash
set -euo pipefail
QT_VERSION="${QT_VERSION:-6.7.3}"
QT_ROOT="${QT_ROOT:-$HOME/Qt}"

[ "$(id -u)" = 0 ] || { echo "error: run as root (sudo $0)." >&2; exit 1; }

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
    ca-certificates curl file git cmake g++-12 ninja-build binutils patchelf python3 python3-pip \
    libhdf5-dev rpm dpkg-dev desktop-file-utils appstream \
    libgl-dev libvulkan-dev libxkbcommon-dev libxkbcommon-x11-0 libegl1 libopengl0 \
    libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-randr0 \
    libxcb-render-util0 libxcb-shape0 libxcb-sync1 libxcb-xfixes0 libxcb-xinerama0 libxcb-xkb1 \
    libwayland-client0 libwayland-cursor0 libwayland-egl1 \
    zlib1g-dev libtbb-dev libocct-foundation-dev libocct-modeling-data-dev \
    libocct-modeling-algorithms-dev libocct-ocaf-dev libocct-data-exchange-dev \
    libocct-visualization-dev \
    libfontconfig1 libfreetype6 libdbus-1-3 libglib2.0-0 libgtk-3-0 libsm6 libice6 \
    libx11-xcb1 libxcb-glx0 libxcb-util1 libxcb-xinput0 \
    xvfb libgl1-mesa-dri

if [ ! -x "$QT_ROOT/$QT_VERSION/gcc_64/bin/qmake" ]; then
    python3 -m pip install --upgrade aqtinstall
    python3 -m aqt install-qt linux desktop "$QT_VERSION" linux_gcc_64 -O "$QT_ROOT"
fi
echo
echo "Ready. Qt: $QT_ROOT/$QT_VERSION/gcc_64"
