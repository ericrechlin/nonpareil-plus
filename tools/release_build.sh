#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build and package a release from a clean checkout, as README.md and RELEASING.md describe: the host
# tools and prepared trees, Windows x64 and x86, the web runtime and the Android APK, then the web and
# native packages, the Classic and Photo pacs, the package-time audit, the Linux .deb and AppImage
# (tools/linux_packages.sh, where Qt 6 is installed), SHA256SUMS and SOURCE-COMMIT (dist/). Where Playwright's
# Chromium starts it then opens the web ZIP with the Classic and Photo pacs in a browser.
#
#   tools/release_build.sh DOWNLOADS     DOWNLOADS holds nonpareil-0.78.tar.gz and the
#                                        AppImage runtime, runtime-x86_64 (fetched if missing)
#
# The APKs are left unsigned: the keys stay on the maintainer's computer. Bring dist/ there and finish it with
# tools/sign_release.py, which signs them, checks the signatures and runs the privacy check with the private terms.
#
# Environment:
#   NP_SIGN_LATER=1      on a machine without the private terms: tools/sign_release.py checks with them
#   HPSLOT_J or NP_JOBS  cores to use (default 2). With 4 or more, independent steps run side by side
#                        and share them; the host, Windows and web trees build at the same time.
#   ANDROID_HOME         the Android SDK (default ~/opt/np-android-sdk)
#   EMSDK_ENV            emsdk_env.sh (default ~/opt/np-emsdk/emsdk_env.sh)
#   NP_PRIVACY_TERMS     required: a file outside the repository with the private terms, one per line, that
#                        the package privacy check and the Lite packer must not find (tools/check_package_privacy.py)
#   NP_TERSER, NP_CSSO   minifiers for the Nonpareil-Lite pages (default: the Emscripten SDK's terser,
#                        and csso from PATH; npm install csso-cli)
#   NP_SKIP_LINUX=1      omit the Linux packages though Qt 6 is here
#   NP_ALLOW_VERSION_REUSE=1  package a VERSION that was already published (a rebuild or dry run)
# Each step's output goes to build/release-logs/STEP.log, its wall time to build/release-logs/times.tsv.
set -euo pipefail
cd "$(dirname "$0")/.."
downloads=$(realpath -m "${1:?usage: tools/release_build.sh DOWNLOADS}")
later=${NP_SIGN_LATER:-0}
if [[ $later == 1 && -z ${NP_PRIVACY_TERMS:-} ]]; then   # the general patterns still run; the terms run in sign_release.py
  export NP_PRIVACY_TERMS=$(mktemp)
  # random: a word written here would be found in the source ZIP
  printf 'no-terms-%s\n' "$(od -An -N16 -tx1 /dev/urandom | tr -d ' \n')" > "$NP_PRIVACY_TERMS"
fi
: "${NP_PRIVACY_TERMS:?release_build: set NP_PRIVACY_TERMS to the file of private terms (kept outside the repository)}"
test -r "$NP_PRIVACY_TERMS" || { echo "release_build: cannot read NP_PRIVACY_TERMS=$NP_PRIVACY_TERMS" >&2; exit 1; }
export NP_PRIVACY_TERMS=$(realpath "$NP_PRIVACY_TERMS")
jobs=${HPSLOT_J:-${NP_JOBS:-2}}
csso=${NP_CSSO:-$(command -v csso || true)}
test -x "$csso" || { echo 'release_build: set NP_CSSO to the csso executable (npm install csso-cli)' >&2; exit 1; }
export ANDROID_HOME=${ANDROID_HOME:-$HOME/opt/np-android-sdk}
export ANDROID_SDK_ROOT=$ANDROID_HOME
emsdk_env=${EMSDK_ENV:-$HOME/opt/np-emsdk/emsdk_env.sh}
logs=build/release-logs
test -z "$(git status --porcelain --untracked-files=no)" || { echo 'release_build: the checkout has changes' >&2; exit 1; }
notes=()   # said at the start and again at the end
if [[ -z $(git tag --list | head -n 1) ]]; then
  notes+=('VERSION CHECKED IN PART: this checkout has no tags, so only the last version from before the tags is known
  (EARLIER in tools/check_version.py); one published since then is not noticed.
  Run python3 tools/check_version.py at this commit in a clone that has all tags, before publishing.')
fi
linux=1
if [[ ${NP_SKIP_LINUX:-0} == 1 ]] || ! command -v qmake6 > /dev/null; then
  linux=0
  notes+=('NO LINUX PACKAGES: '"$([[ ${NP_SKIP_LINUX:-0} == 1 ]] && echo NP_SKIP_LINUX is set || echo Qt 6 is not installed here)"'. The .deb and the AppImage are missing in dist/ (tools/linux_packages.sh).')
else
  tools/linux_packages.sh --check || { echo 'release_build: install it, or set NP_SKIP_LINUX=1' >&2; exit 1; }
fi
browser=1
if ! PYTHONPATH=tools python3 -c 'import PIL
from web_test_support import chromium
with chromium(): pass' > /dev/null 2>&1; then
  browser=0
  notes+=('WEB ZIP NOT TESTED WITH THE FACEPLATE PACS: Playwright with Chromium does not start here. Before publishing, run
  python3 tools/run_web_tests.py --packages dist where it is.')
fi
say_notes() { (( ${#notes[@]} == 0 )) || printf 'release_build: %s\n' "${notes[@]}" >&2; }
say_notes
rm -rf "$logs" dist && mkdir -p "$logs" "$downloads"
printf 'step\tseconds\n' > "$logs/times.tsv"
started=$SECONDS

# step NAME CMD...: run CMD (a function below or a command) in a fresh `bash -e`, so a failing command
# stops its step wherever the step is called from, with its output in the step's log.
step() {
  local name=$1 start=$SECONDS; shift
  echo "release_build: $name" >&2
  if ! J=${J:-$jobs} bash -euo pipefail -c '"$@"' "$name" "$@" > "$logs/$name.log" 2>&1; then
    echo "release_build: $name FAILED (tail of $logs/$name.log):" >&2
    tail -25 "$logs/$name.log" >&2
    return 1
  fi
  printf '%s\t%d\n' "$name" $((SECONDS - start)) >> "$logs/times.tsv"
}

# together SHARE -- 'NAME FUNC' ...: run the functions side by side (one after another below 4 cores),
# each with J=SHARE cores (or all of them when run in turn); fail if any fails.
together() {
  local share=$1; shift 2
  local pids=() spec status=0
  if (( jobs < 4 )); then
    for spec in "$@"; do J=$jobs step $spec || return 1; done
    return 0
  fi
  for spec in "$@"; do J=$share step $spec & pids+=($!); done
  for pid in "${pids[@]}"; do wait "$pid" || status=1; done
  return $status
}

host() {
  mkdir -p android/app/src/main/assets/calculators   # prepared together with the build/ trees
  cmake -S . -B build/native-small -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DNP_SMALL_BUILD=ON -DNP_FETCH_XML=ON
  cmake --build build/native-small --parallel "$J"
  cmake -S . -B build/native-small    # registers the tests that use the prepared calculators
  cmake --build build/native-small --parallel "$J"
}
windows() {   # windows BITS
  rm -rf "build/win$1"
  cmake -S . -B "build/win$1" -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/mingw$1.cmake" -DNP_FETCH_XML=ON \
    -DNP_SMALL_BUILD=ON -DCMAKE_BUILD_TYPE=MinSizeRel
  cmake --build "build/win$1" --parallel "$J" --target nonpareil
}
win64() { windows 64; }
win32() { windows 32; }
web() {
  # shellcheck disable=SC1090
  source "$emsdk_env" > /dev/null 2>&1
  rm -rf build/wasm
  emcmake cmake -S . -B build/wasm -G Ninja -DNP_FETCH_XML=ON -DNP_SMALL_BUILD=ON
  cmake --build build/wasm --target web_frontend --parallel "$J"
}
android() {
  python3 tools/prepare_all.py --tools build/native-small
  (cd android && ./gradlew --max-workers="$J" --no-build-cache --console=plain :app:assembleRelease)
}
tarball() {
  [[ -f $downloads/nonpareil-0.78.tar.gz ]] ||
    curl -fsSL -o "$downloads/nonpareil-0.78.tar.gz" https://www.hpcalc.org/other/pc/nonpareil-0.78.tar.gz
}
web_and_native() {   # package_native lists the web ZIP in SHA256SUMS, so web goes first
  python3 tools/package_web.py --build build/wasm --calculators build/all-calculators
  python3 tools/package_native.py --windows-build build/win64 --windows-x86-build build/win32 \
    --calculators build/all-calculators --apk android/app/build/outputs/apk/release/app-release-unsigned.apk \
    --android-sdk "$ANDROID_HOME" ${NP_ALLOW_VERSION_REUSE:+--allow-version-reuse}
}
lite() {   # every Nonpareil-Lite page, in one ZIP
  # shellcheck disable=SC1090
  source "$emsdk_env" > /dev/null 2>&1
  local terser=${NP_TERSER:-$EMSDK/upstream/emscripten/node_modules/.bin/terser}
  rm -rf build/lite-host build/lite
  cmake -S . -B build/lite-host -G Ninja -DNP_FETCH_XML=ON -DCMAKE_BUILD_TYPE=MinSizeRel
  cmake --build build/lite-host --parallel "$J" --target uasm build_ncd
  emcmake cmake -S . -B build/lite -G Ninja -DNP_FETCH_XML=ON -DNP_SMALL_BUILD=ON -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DCMAKE_PROJECT_INCLUDE="$PWD/lite/targets.cmake" -DNP_LITE_HOST_TOOLS="$PWD/build/lite-host" \
    -DPython3_EXECUTABLE="$(command -v python3)"
  cmake --build build/lite --parallel "$J" --target np_lite_wasm
  python3 tools/package_lite.py --tools build/lite-host --engines build/lite --terser "$terser" --csso "$csso"
}
classic() { python3 tools/classic_faceplates.py "$downloads/nonpareil-0.78.tar.gz" dist --source --android-sdk "$ANDROID_HOME"; }
photo() { python3 tools/photo_faceplates.py dist --source --android-sdk "$ANDROID_HOME"; }
package_times() { HPSLOT_J=$jobs python3 tools/check_package_times.py dist; }
export -f host windows win64 win32 web android tarball web_and_native lite classic photo package_times
export downloads emsdk_env jobs csso

quarter=$(( jobs / 4 > 0 ? jobs / 4 : 1 ))
together "$quarter" -- 'host host' 'win64 win64' 'win32 win32' 'web web'
J=$jobs step android android
J=1 step tarball tarball
J=1 step prepared python3 tools/prepare_all.py --check
mkdir -p dist
packages=('web-and-native web_and_native' 'classic classic')
if [[ -f tools/data/photo-faceplates-blobs.json ]]; then
  packages+=('photo photo')
fi
together 1 -- "${packages[@]}"
# after web-and-native, which writes SHA256SUMS
J=$jobs step lite lite
J=$jobs step package-times package_times
J=1 step package-notices python3 tools/check_package_notices.py dist
if [[ $linux == 1 ]]; then
  HPSLOT_J=$jobs step linux tools/linux_packages.sh "$downloads"
fi
J=1 step checksums python3 tools/release_sums.py dist
J=1 step package-privacy python3 tools/check_package_privacy.py --require-terms dist
notes+=('THE APKS ARE NOT SIGNED: finish dist/ with tools/sign_release.py on the computer that holds the keys (RELEASING.md).')
status=0
if [[ $browser == 1 ]]; then   # last: dist/ is complete, whatever the browser says
  J=1 step web-pacs python3 tools/run_web_tests.py --packages dist --logs "$logs/web-pacs" || {
    status=1
    notes+=("WEB ZIP WITH THE FACEPLATE PACS FAILED ITS TEST: dist/ is complete, but do not publish it before
  $logs/web-pacs is explained.")
  }
fi
printf 'total\t%d\n' $((SECONDS - started)) >> "$logs/times.tsv"
column -t "$logs/times.tsv" >&2 || cat "$logs/times.tsv" >&2
ls -l dist >&2
say_notes
exit $status
