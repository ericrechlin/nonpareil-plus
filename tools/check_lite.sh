#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the Nonpareil-Lite engines, pack every page and check their sizes (lite/size_limits.json).
#
# tools/check.sh runs this after its tests. Environment:
#   EMSDK_ENV    emsdk_env.sh (default ~/opt/np-emsdk/emsdk_env.sh); exit 77 without it
#   NP_JOBS=N    parallel build jobs (default 2); HPSLOT_J takes its place
set -euo pipefail
cd "$(dirname "$0")/.."
emsdk_env=${EMSDK_ENV:-$HOME/opt/np-emsdk/emsdk_env.sh}
if [ ! -f "$emsdk_env" ]; then
  echo "SKIP the Nonpareil-Lite pages: no Emscripten at $emsdk_env (set EMSDK_ENV)"
  exit 77
fi
jobs=${HPSLOT_J:-${NP_JOBS:-2}}
# shellcheck disable=SC1090
source "$emsdk_env" > /dev/null 2>&1
cmake -S . -B build/lite-host -G Ninja -DNP_FETCH_XML=ON -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build/lite-host --parallel "$jobs" --target uasm build_ncd
emcmake cmake -S . -B build/lite -G Ninja -DNP_FETCH_XML=ON -DNP_SMALL_BUILD=ON -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_PROJECT_INCLUDE="$PWD/lite/targets.cmake" -DNP_LITE_HOST_TOOLS="$PWD/build/lite-host" \
  -DPython3_EXECUTABLE="$(command -v python3)" -DNP_LITE_RELEASE_TEST=ON
cmake --build build/lite --parallel "$jobs" --target np_lite_wasm
ctest --test-dir build/lite -R '^lite-(package|sizes)$' --output-on-failure --no-tests=error
