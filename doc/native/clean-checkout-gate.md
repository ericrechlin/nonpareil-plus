# Clean-checkout gate

Tests have repeatedly passed in a long-lived tree, then failed on a clean
checkout. The causes were stale generated assets (the HP-65 skin behind
`hp65-card`), gitignored inputs (manual PDFs for `card-clinical-source` and
`card-manual-collections`) and tests registered without the asset guard
their inputs need (the HP-41 group below). `tools/clean_checkout_gate.sh`
reproduces the documented release procedure from nothing.

```sh
tools/clean_checkout_gate.sh [-j N] [--out DIR] [--remove-clone] [--cmake-arg ARG]... [COMMIT]   # default origin/main
```

`--cmake-arg` (repeatable) is appended to every configure step. Release gates
use it to make optional tests real instead of skipped or unregistered:
`-DPython3_EXECUTABLE=/usr/bin/python3` (a Python with Pillow, or `hp01-assets`
exits 77 and is reported Skipped) and `-DNP_V41_MODULES=<V41 R9O MOD dir>`
(registers `hepax-memory-modules`).


Steps (logs and timings go to the report directory):

1. `git clone --no-local` of this repository into a fresh `mktemp -d`. The
   gate checks out COMMIT detached and requires
   `git status --porcelain --ignored` to be empty. No `build/`, untracked or
   ignored file is shared with any other tree.
2. Configures `build/native-small` (MinSizeRel, `NP_SMALL_BUILD=ON`, Ninja,
   `NP_PREPARE_ASSETS=OFF`) and records the **tier-0** CTest discovery
   count. It then builds the host tools and **runs the tier-0 tests**. A
   test registered there must pass with no prepared assets, or skip and name
   the input it needs (`np_prepared_test` in `CMakeLists.txt`); otherwise it
   silently depends on local state. Later tiers turn `NP_PREPARE_ASSETS`
   back on.
3. Prepares assets as in `README.md`,
   reconfiguring after each tier and
   recording discovery:
   1. `prepare_native.py --output build/calculators`
   2. `prepare_models.py --output build/all-calculators`
   3. `prepare_models.py --output android/app/src/main/assets/calculators`
   4. `prepare_models.py --output build/stamp-calculators --models 67 97`

   All use the gate's own `build/native-small` tools.
4. Rebuilds and runs the full CTest (`--timeout 900`, JUnit output).
5. Writes `report.md` / `report.json` containing:
   - per-step exit codes;
   - discovery per tier;
   - every failed or not-run test with its output tail;
   - CTest-skipped tests;
   - **passing tests whose output reports a skipped section** (for example
     a missing fixture or corpus);
   - every literal CMake `EXISTS` input absent from the clean tree. Those
     tests are not registered at all; the report notes whether each path is
     gitignored.

Exit status is 0 only if every step succeeded, no test failed in either
CTest run, no tier fell below the committed minimum (below), and the full
CTest run left nothing out. It is 77, with a last line that begins
`NOT COMPLETE` and names what is missing, when only the last of these fails:
a skipped test is not a passed test. Skips before the assets are prepared
(step 2) are expected and do not count. Absent gitignored inputs are
reported.

## Guarded tests cannot vanish silently

Most host tests are registered behind `if(EXISTS <prepared input>)`, such as
`build/all-calculators/41cx/41cx.kml`. When an input stops being prepared
(a stock skin dropped from preparation, say), nothing fails: its tests are
not registered, and the count drops. Two guards turn that into a failure.

**`prepared-inputs-registered`** (CTest, `tools/prepared_inputs_guard.py`).
`tests/prepared-inputs.txt` lists every prepared input the guards read: the
KML of each folder in `build/calculators`, `build/all-calculators` and
`build/stamp-calculators`, plus `models.json` and `modules/QUADMEM.MOD`.
The test fails when:

- a prepared tree lacks a listed input, or holds a KML the list lacks;
- only some of the three trees are prepared;
- CMake last ran before an input was prepared;
- a guard in `CMakeLists.txt` reads an input the list does not have.

The Android assets copy, when present, must match `build/all-calculators`.
With nothing prepared, the test is skipped (exit 77).

A failure names the missing input, the `CMakeLists.txt` lines that guard on
it, and the tests it unregisters. Glob-registered groups (`model-*`,
`debugger-*`, `display-value-*`, `display-coverage-*`, `register-rows-all`,
`paused-display-*`) are named as patterns. Tests that fall back to a
smaller run, such as `control-at`, are listed separately.

The map comes from reading `CMakeLists.txt` as CMake: `foreach` over literal
lists is unrolled, `set`, `list`, `string` and `file(GLOB)` are evaluated, and
function calls are followed. It is checked against CMake itself: with
`build/stamp-calculators/97`, `all-calculators/41cx`, `34c`, `10`, `97`,
`calculators/15c` or `modules/QUADMEM.MOD` hidden, every test that
disappears is one the map names. The exceptions are glob-group members,
which it names by pattern.

`tools/prepared_inputs_guard.py map [INPUT...]` prints what each input
guards. When preparation changes on purpose, `update` rewrites the list;
removing a line removes coverage, and the commit should say so.
CTest `repo-policy` (`tests/test_repo_policy.py`) plants each violation, and a tier below the
floor, and requires each to fail.

**The committed minimum** (`tests/clean-checkout-minimum.tsv`). The gate
compares each tier's discovery count, and the full CTest run's test count,
with the floor recorded in the commit under test. A count below the floor
fails the gate, and the report marks the row **below**. Options that add
tests (`NP_V41_MODULES`, Pillow) only raise counts. When tests are removed on
purpose, lower the floor in the same commit. Raise it when a release gate
shows more tests.

Tier 0 is configured with `-DNP_PREPARE_ASSETS=OFF`. Before that change, the
tier-0 build ran the automatic preparation, so every tree existed when the
tier-0 CTest ran. The 0.18 gate's tiers 1 and 2 therefore both counted 1873.

The floor's first values come from a gate run on `06b36a6e` (2026-11-16,
`-j 4`, `--cmake-arg -DPython3_EXECUTABLE=/usr/bin/python3`):

| Asset tier | 0.18 (`9ee682e2`, automatic preparation at tier 0) | `06b36a6e` = minimum |
|---|---:|---:|
| 0: nothing prepared | 198 | 203 (203 pass) |
| 1: + `build/calculators` | 1873 | 209 |
| 2: + `build/all-calculators` | 1873 | 1023 |
| 3: + Android assets | 1874 | 1024 |
| 4: + `build/stamp-calculators` | 1874 | 1887 |
| Full CTest | 1874/1874 pass | 1887/1887 pass |

In that run, `prepared-inputs-registered` was skipped at tier 0 (nothing
prepared) and passed in the full run, with all four trees present.

## Results, 2026-11-13

Runs used `-j 4` on this host with Ninja and CMake 4.4; each took about
20 minutes, mostly in the full CTest.

| Asset tier | before the guards | with guards |
|---|---:|---:|
| 0: nothing prepared | 33 (**26 pass, 7 fail**) | 26 (26 pass) |
| 1: + `build/calculators` | 37 | 30 |
| 2: + `build/all-calculators` | 480 | 480 |
| 3: + Android assets | 483 | 483 |
| 4: + `build/stamp-calculators` | 1340 | 1340 |
| Full CTest | 1340/1340 pass | 1340/1340 pass |
| Gate exit | 1 | 0 |

**The 7 HP-41 failures** (`ncd-errors`, `kml-commands`, `hepax-rambox`,
`rambox`, `rollover-41c`, `rollover-41cv`, `rollover-41cx`) belong to the
same class as earlier clean-checkout failures. All seven read
`build/all-calculators/<model>/<model>.kml`. Unlike their neighbors, they
were registered without an `EXISTS` guard. With no prepared assets they
are discovered and fail: `rollover` aborts in `np_has_rollover()`, and the
others fail to open the skin. Once assets are prepared they pass, so the
0.12 gate, which prepared every tier before testing, never saw them. A
static audit of `CMakeLists.txt` finds no other unguarded registration of a
prepared-tree input. Each test is guarded in its own commit
(`f015c45`, `13e6b98`, `cadcbfb`, `1733695`, `59fd906`).

**Reported, not fatal**:

- The hashes of the HP-67/97 manual PDFs, which are not in the repository, are
  checked by hand: `tools/test_manual_collections.py --manuals`.
- `card-clinical-source` is not registered without the gitignored
  `pacs/manuals-hp67-97/67-clinical.pdf` (`CMakeLists.txt` EXISTS gate).

`hp65-card` passed on both clean runs. A fresh `prepare_models.py`
regenerates the HP-65 skin whose staleness caused its earlier failure.

Not covered by this gate: Win32 and Android builds and runtimes, Web,
and anything gated on files that are gitignored here.
