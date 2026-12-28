#!/bin/sh -e
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the universal macOS app and write dist/nonpareil-plus.dmg.
#
#   tools/macos_packages.sh           build the DMG
#   tools/macos_packages.sh --deploy  existing tests, then the DMG, then gh release upload
#   tools/macos_packages.sh --check   say what is missing here (status 1), or nothing
#
# Development `make` keeps the native Homebrew Qt tree in build/qt-macos. This script
# builds build/qt-macos-universal against the official Qt 6.12.1 kit (NP_QT_ROOT, or
# the pinned download into build/qt-official). HPSLOT_J or NP_JOBS: cores (default 2).

cd "$(dirname "$0")/.."
jobs=${HPSLOT_J:-${NP_JOBS:-2}}
qt_root=${NP_QT_ROOT:-$PWD/build/qt-official/6.12.1/macos}
archive_dir=$PWD/build/qt-official-dl

need() {
  command -v "$1" >/dev/null 2>&1 || echo "$1"
}

missing() {
  [ "$(uname -s)" = Darwin ] || echo 'macOS'
  need clang
  need cmake
  need ninja
  need lipo
  need codesign
  diskutil image create from --help >/dev/null 2>&1 || echo 'diskutil image create from (a newer macOS)'
  need ditto
  need iconutil
  if command -v python3 >/dev/null 2>&1; then
    python3 -c 'from PIL import Image; Image.Resampling.LANCZOS' 2>/dev/null || echo 'Pillow 9.1 or later for python3'
  else
    echo 'python3 with Pillow'
  fi
  command -v 7z >/dev/null 2>&1 || command -v 7zz >/dev/null 2>&1 || echo '7z (p7zip)'
}

if [ "${1:-}" = --check ]; then
  lacks=$(missing)
  [ -z "$lacks" ] || { echo "macos_packages: missing here: $lacks" >&2; exit 1; }
  exit 0
fi

if [ "${1:-}" = --deploy ]; then
  exec python3 tools/macos_deploy.py
fi

lacks=$(missing)
[ -z "$lacks" ] || { echo "macos_packages: missing here: $lacks" >&2; exit 1; }

sevenz=$(command -v 7z || command -v 7zz)

fetch_qt() {
  mkdir -p "$archive_dir" "$qt_root"
  python3 - "$qt_root" "$archive_dir" "$sevenz" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0, 'tools')
import package_macos as pm

qt_root, archive_dir, sevenz = map(Path, sys.argv[1:])
marker = qt_root / 'lib' / 'cmake' / 'Qt6' / 'Qt6Config.cmake'
deploy = qt_root / 'bin' / 'macdeployqt'
multimedia = qt_root / 'lib' / 'cmake' / 'Qt6Multimedia' / 'Qt6MultimediaConfig.cmake'
plugin = qt_root / 'plugins' / 'multimedia' / pm.DARWIN_PLUGIN
required = (marker, deploy, multimedia, plugin)
if all(path.is_file() for path in required):
    raise SystemExit(0)
archive_dir.mkdir(parents=True, exist_ok=True)
import subprocess, urllib.request
for spec in pm.QT_ARCHIVES.values():
    dest = archive_dir / spec['file']
    if not dest.is_file() or pm.sha256(dest) != spec['sha256']:
        url = f"{spec.get('base', pm.QT_BASE)}/{spec['file']}"
        print('fetch', url)
        urllib.request.urlretrieve(url, dest)
        got = pm.sha256(dest)
        if got != spec['sha256']:
            dest.unlink()
            raise SystemExit(f"{spec['file']}: SHA-256 {got}, expected {spec['sha256']}")
    subprocess.run([str(sevenz), 'x', '-y', f'-o{qt_root}', str(dest)], check=True)
for path in required:
    if not path.is_file():
        raise SystemExit(f'Missing Qt kit file: {path}')
PY
}

if [ ! -f build/all-calculators/models.json ]; then
  cmake -S . -B build/native-small -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DNP_SMALL_BUILD=ON
  cmake --build build/native-small -j "$jobs"
fi

if [ -n "${NP_QT_ROOT:-}" ]; then
  qt_root=$NP_QT_ROOT
else
  fetch_qt
fi

universal=ON
host_arch=
if python3 -c 'import sys; sys.path.insert(0,"tools"); import package_macos as pm; sys.exit(0 if pm.universal_possible(sys.argv[1]) else 1)' "$qt_root"; then
  arches='arm64;x86_64'
else
  echo 'macos_packages: universal Qt or the x86_64 toolchain is not available; packing the host architecture' >&2
  universal=OFF
  host_arch=--host-arch
  arches=$(uname -m)
fi

cmake -S . -B build/qt-macos-universal -G Ninja -DNP_QT=ON \
  -DPython3_EXECUTABLE="$(command -v python3)" \
  -DNP_QT_ROOT="$qt_root" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="$arches" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=14.4
cmake --build build/qt-macos-universal -j "$jobs" --target nonpareil-plus

mkdir -p dist
python3 tools/package_macos.py \
  --exe build/qt-macos-universal/native/qt/nonpareil-plus \
  --calculators build/all-calculators \
  --macdeployqt "$qt_root/bin/macdeployqt" \
  --output-dir dist \
  $host_arch
echo "wrote dist/nonpareil-plus.dmg"
