#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Clean-checkout test gate. Clones COMMIT into a fresh mktemp directory (no
# shared build/, no ignored or untracked files), prepares assets exactly as
# documented (README.md), builds
# build/native-small, runs the full CTest and reports:
#   - CTest discovery counts at each asset tier,
#   - every failing / not-run test with its output tail,
#   - every test that passed while reporting a skipped section,
#   - every CMake EXISTS gate whose input is absent in the clean tree
#     (gitignored inputs such as manual PDFs; those tests are not registered),
#   - any tier, or the full run, below the commit's committed minimum
#     (tests/clean-checkout-minimum.tsv), which fails the gate.
# See doc/native/clean-checkout-gate.md.
#
# Usage: tools/clean_checkout_gate.sh [options] [COMMIT]   (default origin/main)
#   -j N            build/test parallelism (default 4)
#   --out DIR       report directory (default <workdir>/report)
#   --remove-clone  delete the clone and builds afterwards (report is kept)
#   --cmake-arg ARG extra argument for every CMake configure (repeatable), e.g.
#                   -DPython3_EXECUTABLE=/usr/bin/python3 or -DNP_V41_MODULES=DIR
# Exit status: 0 only if every step succeeded and CTest had no failure; 77 when nothing failed
# but a test was skipped, whole or in part (NP_ALLOW_SKIP, see tools/check_result.py).
set -uo pipefail

JOBS=4 OUT= REMOVE=0 COMMIT=origin/main
CMAKE_EXTRA=()
while [ $# -gt 0 ]; do
	case "$1" in
	-j) JOBS=$2; shift 2 ;;
	--out) OUT=$2; shift 2 ;;
	--remove-clone) REMOVE=1; shift ;;
	--cmake-arg) CMAKE_EXTRA+=("$2"); shift 2 ;;
	-h|--help) sed -n '2,20p' "$0"; exit 0 ;;
	-*) echo "unknown option $1" >&2; exit 2 ;;
	*) COMMIT=$1; shift ;;
	esac
done

REPO=$(git -C "$(dirname "$0")/.." rev-parse --show-toplevel) || exit 2
SHA=$(git -C "$REPO" rev-parse --verify --quiet "$COMMIT^{commit}") || { echo "unknown commit $COMMIT" >&2; exit 2; }
WORK=$(mktemp -d "${TMPDIR:-/tmp}/np-clean-gate.XXXXXX") || exit 2
SRC=$WORK/src
OUT=${OUT:-$WORK/report}
mkdir -p "$OUT" || exit 2
OUT=$(cd "$OUT" && pwd)
BUILD=build/native-small
STEPS=$OUT/steps.tsv
: > "$STEPS"
FAILED=0

log() { printf '%s\n' "$*" | tee -a "$OUT/gate.log" >&2; }
# step NAME COMMAND...: run in $SRC, log to $OUT/NAME.log, record status/time.
step() {
	local name=$1; shift
	local start=$(date +%s) rc
	log "== $name: $*"
	(cd "$SRC" && "$@") > "$OUT/$name.log" 2>&1
	rc=$?
	printf '%s\t%s\t%s\n' "$name" "$rc" "$(( $(date +%s) - start ))" >> "$STEPS"
	[ $rc -eq 0 ] || { log "!! $name failed (rc=$rc), see $OUT/$name.log"; FAILED=1; }
	return $rc
}
count() { # tier [cmake args] -> discovered test count (after a reconfigure)
	local tier=$1; shift
	step "configure-$tier" cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DNP_SMALL_BUILD=ON "$@" "${CMAKE_EXTRA[@]}" || return 1
	local n
	n=$(cd "$SRC" && ctest --test-dir "$BUILD" -N 2>/dev/null | sed -n 's/^Total Tests: //p')
	printf '%s\t%s\n' "$tier" "${n:-?}" >> "$OUT/discovery.tsv"
	log "   discovery $tier: ${n:-?} tests"
}

log "clean-checkout gate: $COMMIT = $SHA"
log "workdir $WORK; report $OUT; jobs $JOBS"
: > "$OUT/discovery.tsv"

# (1) Fresh clone: objects copied, not hardlinked; only tracked files.
log "== clone $REPO -> $SRC"
git clone --quiet --no-local --no-checkout "$REPO" "$SRC" > "$OUT/clone.log" 2>&1 || { log "clone failed"; exit 1; }
if ! git -C "$SRC" cat-file -e "$SHA^{commit}" 2>/dev/null; then
	# Remote-tracking refs are not cloned; fetch the exact commit.
	git -C "$SRC" fetch --quiet "$REPO" "$SHA" >> "$OUT/clone.log" 2>&1 || { log "cannot fetch $SHA"; exit 1; }
fi
git -C "$SRC" checkout --quiet --detach "$SHA" >> "$OUT/clone.log" 2>&1 || { log "checkout failed"; exit 1; }
if [ -n "$(git -C "$SRC" status --porcelain --ignored)" ]; then
	log "clone is not pristine"; git -C "$SRC" status --porcelain --ignored >> "$OUT/clone.log"; exit 1
fi
git -C "$SRC" log -1 --format='%H %ci %s' > "$OUT/commit.txt"

# (2)-(3) Tiers. Host tools come from the gate's own build/native-small.
# Tier 0 builds without the automatic preparation (NP_PREPARE_ASSETS), which
# would otherwise prepare every tree before the tier-0 CTest runs.
count 0-none -DNP_PREPARE_ASSETS=OFF
step build-tools cmake --build "$BUILD" -j "$JOBS"
# Tests discovered with no prepared assets must pass without them; a failure
# here means a test silently depends on local generated or ignored state.
# NP_ALLOW_SKIP is for the report at the end, not for the tests themselves.
step ctest-tier0 env -u NP_ALLOW_SKIP ctest --test-dir "$BUILD" -j "$JOBS" --timeout 900 --output-on-failure \
	--output-junit "$OUT/ctest-tier0-junit.xml"
step prepare-native python3 tools/prepare_native.py --output build/calculators
count 1-calculators -DNP_PREPARE_ASSETS=ON
step prepare-all python3 tools/prepare_models.py --output build/all-calculators --tools "$BUILD"
count 2-all-calculators
step prepare-android python3 tools/prepare_models.py --output android/app/src/main/assets/calculators --tools "$BUILD"
count 3-android-assets
step prepare-stamp python3 tools/prepare_models.py --output build/stamp-calculators --models 67 97 --tools "$BUILD"
count 4-stamp-calculators
# Record the prepared trees' input digest (and the Android copy's), as the
# prepared-assets-current fixture requires; the hand preparation above does not.
step prepare-record python3 tools/prepare_all.py --tools "$BUILD"
step build cmake --build "$BUILD" -j "$JOBS"

# (4) Full CTest; JUnit keeps the output of passing tests for skip detection.
step ctest env -u NP_ALLOW_SKIP ctest --test-dir "$BUILD" -j "$JOBS" --timeout 900 --output-on-failure \
	--output-junit "$OUT/ctest-junit.xml" --test-output-size-passed 10000000 --test-output-size-failed 10000000

# (5) Report.
python3 "$REPO/tools/clean_checkout_report.py" --src "$SRC" --out "$OUT" --commit "$SHA" --requested "$COMMIT"
RC=$?
[ $FAILED -eq 0 ] && { [ $RC -eq 0 ] || [ $RC -eq 77 ]; } || RC=1
if [ $REMOVE -eq 1 ]; then
	rm -rf "$SRC"; rmdir "$WORK" 2>/dev/null   # kept only if the report lives inside it
	log "clone removed"
fi
log "report: $OUT/report.md (exit $RC)"
exit $RC
