#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the Linux program and package it: dist/nonpareil-plus-VERSION-amd64.deb and
# dist/nonpareil-plus-VERSION-x86_64.AppImage. tools/release_build.sh runs this where Qt 6 is installed.
#
#   tools/linux_packages.sh DOWNLOADS    DOWNLOADS holds runtime-x86_64, the AppImage runtime (fetched if missing;
#                                        tools/package_linux.py names its release and checks its SHA-256)
#   tools/linux_packages.sh --check      only say what is missing on this machine (status 1), or nothing
#
# Needs Ubuntu 24.04 (the AppImage carries its Qt and libraries), with: qt6-base-dev qt6-wayland qt6-multimedia-dev
# libxml2-dev dpkg-dev fakeroot squashfs-tools, and the prepared trees (build/all-calculators).
# HPSLOT_J or NP_JOBS: cores to use (default 2).
set -euo pipefail
cd "$(dirname "$0")/.."

missing() {
  local plugins
  plugins=$(qmake6 -query QT_INSTALL_PLUGINS 2>/dev/null) || { echo 'Qt 6 (qt6-base-dev)'; return; }
  compgen -G "$plugins/platforms/libqwayland*.so" > /dev/null || echo "Qt's Wayland plugin (qt6-wayland)"
  command -v mksquashfs > /dev/null || echo 'mksquashfs (squashfs-tools)'
  command -v dpkg-deb > /dev/null || echo 'dpkg-deb (dpkg-dev)'
  command -v fakeroot > /dev/null || echo 'fakeroot'
  pkg-config --exists Qt6Multimedia || echo 'qt6-multimedia-dev'
  [[ -f $plugins/multimedia/libgstreamermediaplugin.so ]] || echo 'Qt Multimedia GStreamer plugin'
  pkg-config --exists libxml-2.0 || echo 'libxml2-dev'
}
lacks=$(missing)
if [[ -n $lacks ]]; then
  echo "linux_packages: missing here: ${lacks//$'\n'/, }" >&2
  exit 1
fi
[[ ${1:?usage: tools/linux_packages.sh DOWNLOADS} != --check ]] || exit 0

downloads=$(realpath -m "$1")
jobs=${HPSLOT_J:-${NP_JOBS:-2}}
runtime=$downloads/runtime-x86_64
mkdir -p "$downloads" dist
if [[ ! -f $runtime ]]; then
  curl -fsSL -o "$runtime.part" "$(python3 -c 'import sys; sys.path.insert(0, "tools"); import package_linux; print(package_linux.RUNTIME_URL)')"
  mv "$runtime.part" "$runtime"
fi
# The system's libxml2, never NP_FETCH_XML: that links a copy into the program, and the .deb would not depend on libxml2.
rm -rf build/linux build/linux-packages
# One time for the whole build, the commit's: Qt's resource compiler writes the times of the embedded fonts into the
# program, and a checkout gives them the time it was made. So two builds of one commit are the same, byte for byte.
SOURCE_DATE_EPOCH=$(git log -1 --format=%ct)
export SOURCE_DATE_EPOCH
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DNP_QT=ON -DNP_FETCH_XML=OFF -DNP_FAST_LINKER=OFF
cmake --build build/linux --parallel "$jobs" --target nonpareil-plus
python3 tools/package_linux.py --exe build/linux/native/qt/nonpareil-plus --calculators build/all-calculators \
  --qt-plugins "$(qmake6 -query QT_INSTALL_PLUGINS)" --appimage-runtime "$runtime" --output-dir build/linux-packages
# The AppImage's folder, as a tar, stays in build/linux-packages: it is not a release file.
mv build/linux-packages/*.deb build/linux-packages/*.AppImage dist/
python3 tools/release_sums.py dist
