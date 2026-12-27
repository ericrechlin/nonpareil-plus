#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# The local check to run before a release (there is no hosted CI).
#
#   tools/check.sh           host build + the default tests (sampled sweeps; under 15 CPU-minutes)
#   tools/check.sh --full    host build + the default and release-only tests (a larger sample of
#                            faces, cards and books; before a release); it needs ANDROID_HOME for the
#                            Linux-hosted Android tests and stops if they cannot be registered
#                            Both then build the Nonpareil-Lite pages and check their sizes
#                            (tools/check_lite.sh). --full stops at the start without Emscripten.
#   tools/check.sh --quick   repository policy tests only (no compiler needed)
#   tools/check.sh --web     the quick tier of the browser scripts against build/wasm (see
#                            README-web.md: it needs the native and wasm builds, Playwright and Chromium)
#
# Exit status: 0 when everything ran and passed, 77 when nothing failed but something was left out
# (no Pillow, node, Android SDK, Emscripten ...): the last line then begins NOT COMPLETE and names it.
# A release sweep whose files have not changed since a recorded pass counts as passed, and is named.
#
# Environment:
#   NP_ALLOW_SKIP    TEST:REASON... that may be left out here, such as source-policy:private-terms on a
#                    machine that must not have them; the last line still names it (tools/check_result.py)
#   NP_JOBS=N        parallel build and test jobs (default 2)
#   NP_SLOT=CMD      on a shared machine, run under a job-slot command (`CMD -k K -- ...`)
#                    that waits for K free cores and sets HPSLOT_J to K: K is 2 for the
#                    default tests and 8 for --full (the default and release-only tests);
#                    --quick runs without a slot
#   HPSLOT_J=N       set by the slot command; it takes the place of NP_JOBS
set -eu
mode=${1:-default}
if [ -n "${NP_SLOT:-}" ] && [ -z "${HPSLOT_J:-}" ] && [ "$mode" != --quick ] && [ "$mode" != --web ]; then
  if [ "$mode" = --full ]; then k=8; else k=2; fi
  exec "$NP_SLOT" -k "$k" -- "$0" "$@"
fi
cd "$(dirname "$0")/.."
jobs=${HPSLOT_J:-${NP_JOBS:-2}}
build=build/native-small

if [ "$mode" = --quick ]; then
  set --
  for test in source_policy tool_inputs license_inventory check_version public_copy repo_policy release_stamps check_result; do
    if [ "$test" = source_policy ] && [ -f nui/stock-art-omitted.txt ]; then continue; fi
    set -- "$@" "tests/test_$test.py"
  done
  exec python3 tools/check_result.py --scripts "$@"
fi

if [ "$mode" = --web ]; then
  exec python3 tools/run_web_tests.py --tier quick ${NP_SLOT:+--slot "$NP_SLOT"} --jobs "${NP_JOBS:-2}"
fi

if [ "$mode" = --full ] && [ -z "${ANDROID_HOME:-}${ANDROID_SDK_ROOT:-}" ] &&
   ! grep -qs '^NP_ANDROID_SDK:PATH=.' "$build/CMakeCache.txt"; then
  echo 'check.sh --full: set ANDROID_HOME to the Android SDK; the full suite includes the Linux-hosted Android tests' >&2
  exit 1
fi
emsdk_env=${EMSDK_ENV:-$HOME/opt/np-emsdk/emsdk_env.sh}
if [ "$mode" = --full ] && [ ! -f "$emsdk_env" ]; then
  echo "check.sh --full: no Emscripten at $emsdk_env (set EMSDK_ENV); the full suite includes the Nonpareil-Lite pages" >&2
  exit 1
fi
release=OFF
[ "$mode" = --full ] && release=ON
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DNP_SMALL_BUILD=ON -DNP_RELEASE_TESTS=$release
cmake --build "$build" -j "$jobs"
# The second configure registers the tests that use the prepared calculators. The full
# suite requires the Linux-hosted Android tests: their configure fails, naming what is missing.
if [ "$mode" = --full ]; then require=ON; else require=OFF; fi
cmake -S . -B "$build" -DNP_REQUIRE_ANDROID_HOST_TESTS=$require
cmake --build "$build" -j "$jobs"
report=$PWD/$build/check-result.xml
rm -f "$report"
set -- --test-dir "$build" -j "$jobs" --output-on-failure --output-junit "$report" \
  --test-output-size-passed 10000000 --test-output-size-failed 10000000
if [ "$mode" != --full ]; then set -- "$@" -LE release; fi
# What may be left out is for the report at the end, not for the tests themselves.
if ! env -u NP_ALLOW_SKIP ctest "$@"; then
  python3 tools/check_result.py "$report" || true
  exit 1
fi
set --
lite=0
tools/check_lite.sh || lite=$?
if [ "$lite" = 77 ]; then
  set -- --left-out "lite-pages: the Nonpareil-Lite pages were not built, no Emscripten at $emsdk_env (set EMSDK_ENV)"
elif [ "$lite" != 0 ]; then
  exit "$lite"
fi
python3 tools/check_version.py || echo 'note: VERSION must change before the next release (see above)'
exec python3 tools/check_result.py "$report" "$@"
