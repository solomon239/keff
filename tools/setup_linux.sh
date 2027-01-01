#!/usr/bin/env bash
set -e
sudo_cmd=""
if [ "$(id -u)" != "0" ] && command -v sudo >/dev/null 2>&1; then sudo_cmd="sudo"; fi
$sudo_cmd apt-get update -qq || true
DEBIAN_FRONTEND=noninteractive $sudo_cmd apt-get install -y -qq cmake ninja-build g++ git \
    qt6-base-dev qt6-base-dev-tools libqt6opengl6-dev libgl-dev libhdf5-dev zlib1g-dev libtbb-dev libfontconfig-dev libocct-foundation-dev libocct-modeling-data-dev \
    libocct-modeling-algorithms-dev libocct-ocaf-dev libocct-data-exchange-dev libocct-visualization-dev xvfb \
    libgl1-mesa-dri mesa-utils
pip install -q --break-system-packages h5py numpy pillow 2>&1 | tail -1 || true
echo "toolchain ready"
