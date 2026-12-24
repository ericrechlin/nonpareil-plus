# CTest areas

## Default and release runs

A plain `ctest` (and `make check`, `tools/check.sh`) runs the default tests: every model's
emulation, debugger and display checks, and the face, card, book and module sweeps on a
representative sample: about 15 minutes serially, 2 at -j8. A change is checked with its area
(`ctest -L <area> -j4`, under a minute each; see the table below). `make check-full`
(`tools/check.sh --full`) configures with `-DNP_RELEASE_TESTS=ON`, which adds the release-only
tests, labeled `release`: the same sweeps on a larger sample of faces, cards and books and on every
HP-41 module, and the checks that generated files are current. Run it before a release. Without that option, the release-only
tests are not registered at all.

**Samples in the release run.** The release run of the per-face sweeps `face-assets`, `face-pixels`,
`face-app`, `face-pressed`, `face-render`, `display-magnify` and `face-switch` takes the default
sample and `NP_RELEASE_EXTRA` (one more of each family, cap kind and display path: the 45, 12c, 38e, 41c, 21, 91
and 65), not every face. The corpora take fixed samples: six more of the 43 HP-67/97 books (eight in all),
every fourth Users' Library pac, HP-41 pac and HP-41 book, every fourth card program, the two smallest
shards of the ROM program library, four of the twelve HP-41 layouts for the
overlay fit, and two faces of each key cap kind for the key-press check (every key of the 45, 34C, 15C and
HP-10). The faces and books left out are the same code and data as the ones kept; a bug found on a face or
book outside the sample goes into the sample.

**Stamps.** A release sweep that only reads files (the faces, cards, books, ROMs and scripts) gives the
same answer until one of them changes. `tests/release-stamps.json` names each such sweep (a whole batch,
`<batch>-release/*`, or a single test), the source directories it reads (the group `sources`: whole
directories, minus a few front-end and packaging files no sweep opens), and, once a green release run
recorded it, a hash of those files with the commit and the day of the run. `tools/ctest_batch.py` (and `tools/release_stamp.py run` for a plain
test) does not run a case again whose hash is current: it counts as passed, with the line `RECORDED ... passed on
DATE at commit X, inputs unchanged since`, and `tools/check.sh` lists it at its end; any change
under the directories, to the test lists in CMake, or to the tests runs it. A passing case notes its hash
under `build/release-stamps-pending`; `python3 tools/release_stamp.py record` writes the notes into the
stamp file (the release staging step does this after a green full run, on the clean release commit: a
modified or untracked input means no stamp). `NP_STAMP_FORCE=1` runs everything, as before; do that every
fifth release and whenever a sweep's `paths` are edited.

The files a sweep opens must be inside what it declares, and `tests/test_release_stamps.py` (part of
`tools/check.sh --quick`) checks that: a full run with `NP_STAMP_TRACE=1` (an `LD_PRELOAD` shim,
`tools/openlog.c`) records the files and folders each sweep opened, outside `build/`, in the stamp file,
and the quick check fails for an opened path outside the declared inputs, for a stamp without a recorded
trace, and for a `nonpareil_core` source that an exclusion hides. When a sweep starts reading a new
directory, add it to its `paths` and run the full suite once with `NP_STAMP_TRACE=1`.

**Skipped is not passed.** A test that cannot check something here ends with exit code 77, or prints a line that
begins with `SKIP` and says why; a test this machine has no tool for is registered as skipped (`np_no_tool` in
CMakeLists.txt). `tools/check.sh` then ends with `NOT COMPLETE`, the names and exit status 77
(`tools/check_result.py`). A test that no check starts stands in `tests/by-hand.tsv` with the reason;
`tests/test_check_result.py` fails for one that stands nowhere.

**Batches.** Many small checks run as one CTest entry, a batch (cmake/np_test_batches.cmake). The
entry runs `tools/ctest_batch.py` on a manifest in `<build>/ctest-batches/<batch>.tsv`, prints
`PASS`, `FAIL` or `SKIP` for each case by name, and lists the failures at the end with the tail of
their output. Every case runs even after one fails. To run some cases of a batch:

    python3 tools/ctest_batch.py <build>/ctest-batches/<batch>.tsv --list
    python3 tools/ctest_batch.py <build>/ctest-batches/<batch>.tsv --only '<regex>'

A batch runs its cases in `<build>/ctest-batches/<batch>.work`, so two batches running at once
never share a test's scratch files. Each case has a time limit of `NP_BATCH_CASE_TIMEOUT` seconds
(900 by default; the release batches set 3600).

**The sample.** `NP_TEST_SAMPLE` in cmake/np_test_batches.cmake names one model per family and CPU,
then one face of each other kind (landscape, portrait, early ROM, old screen, DM style, blank,
guise, large screen). A per-face sweep (`np_sweep`) runs those faces by default and every other
face in its release batch, `<batch>-release`. Some checks take their own small sample: a list of
models or faces, every Nth case, or one shard of a corpus (see the registration in
CMakeLists.txt); their release batches run the rest.

**Emulation checks.** The full run includes the default entries. A selection
of only the `release` label omits the default sample.

- `hp41-card-table` alternates the HP-67 and HP-97 across all 250 rows.
  Release checks each row on the other source calculator.
- `hp41-module-catalog` covers the catalog modes and known opcode exceptions
  on all three calculators. Release adds the remaining modules.
- `program-library-rom` takes one shard in 32 from the regular and HP-75
  streams. Release covers the other indices. The Voyager book examples and
  verified readbacks run in `step-coverage-voyager`.
- `hp95c-oh` checks all handbook printouts by default. `hp95c-handbook-release`
  covers the separate generated keyboard experiments.
- The three `panamatik-lp` parts cover both boards, an HP-34C application
  and an HP-33E user program. Release adds the other calculators, menu
  entries, library cases and the three full sleep intervals.
- Linux clock tests control time inside the test executable. `hp41-host-clock`
  covers the 41CX and a 41CV with a Time module, including state restoration
  and changes of speed. Other hosts use the system clock.

**New tests.** A new test checks one behavior in a few seconds. Sample a few representative
faces, keys, sizes or modules instead of sweeping all of them; a full sweep goes into a release
batch. A one-off fix gets a test only when it guards a crash, data loss or a platform contract.
Prefer extending an existing test (or adding a case to its batch) to adding a CTest entry. Keep each area
under a minute at -j4: a check that runs long in one process can run as parts side by side
(`panamatik-lp-1` to `-3`), and RUN_SERIAL is only for tests that
need the machine to themselves (the "RUN_SERIAL is kept only" comment in CMakeLists.txt
lists them).

## Areas

Every test carries one or more area labels (cmake/np_test_labels.cmake, included last from
CMakeLists.txt). Run one area with `ctest -L <area>`, and combine as usual
(`ctest -L 'faces|kml' -j2`). Run an area from the CMake build directory, not the source tree.

How a label is chosen: topic labels (`cards`, `programs`, `faces`, `kml`, `web`, `android`,
`win32`, `display`, `peripherals`) go by what the test checks, from its name; `core` is every test
with no topic label. Family labels (`classic`, `woodstock`, `spice`, `topcat`, `voyager`, `hp41`, `hp01`,
`95c`) go by the model named in the test (a token between dashes: `face-pixels-25c-old` is
`woodstock`), so a test for one model can be in two areas. A batch named for a family
(`model-woodstock`) carries that family's label. Card and program tests are left out of the
family labels, so `ctest -L classic` is not mostly pac replays. A test whose name names no model
has no family label. `pacs` marks the card pac replays, and `release` the release-only batches.

## Earlier timing reference

These measurements predate the combined HP-41 clock and ROM checks.
They show wall time of `ctest -L <area> -j4` in a 4-core job on a lightly loaded 12-core WSL2 machine (build type
Release with asserts; the prepared-assets fixture included). An entry can be in two areas. The whole
default run takes about 2 minutes at -j8.

| Label | What | Entries | Wall at -j4 | Slowest |
|---|---|---:|---:|---|
| `classic` | HP-35, 45, 55, 65, 70, 80 (and the 35 variants) | 18 | 4 s | |
| `woodstock` | HP-19C, 21, 22, 25, 25C, 27, 29C, 67 | 20 | 4 s | display-coverage-woodstock 3 s |
| `spice` | HP-31E, 32E, 33C/E, 34C, 37E, 38C/E | 8 | 7 s | display-coverage-spice 2 s |
| `topcat` | HP-91, 92, 95C, 97 | 30 | 14 s | topcat-paper-advance 13 s, display-coverage-topcat 2 s |
| `voyager` | HP-10C, 11C, 12C, 15C, 16C | 28 | 4 s | face-annunciators-voyager 2 s, face-voyager-dm-style 1 s |
| `hp41` | HP-41C/CV/CX, v41 conformance, overlays, modules, HP-IL | 52 | 41 s | hp41-host-clock-cx 35 s, hp41-hpil-virtual 25 s |
| `hp01` | HP-01 and the Cricket core | 14 | 4 s | face-rule-hp01-display 2 s, face-rule-hp01-jost 1 s |
| `95c` | HP-95C reconstruction | 18 | 19 s | hp95c-oh 18 s, hp95c-print 10 s |
| `cards` | magnetic cards and card pacs | 66 | 13 s | card-library-ink 12 s, card-vector-scans 12 s |
| `programs` | program libraries and books | 18 | 39 s | program-books 19 s, program-library-rom 15 s |
| `web` | web front end | 4 | 3 s | web-build-checksums 2 s, web-typecheck 1 s |
| `android` | Android assets and policy | 5 | 7 s | package-android-assets 6 s, android-dm-style-selection 1 s |
| `win32` | Windows front end (the PowerShell ones skip off Windows) | 5 | 10 s | win32-paste 9 s, win32-ux-policy 1 s |
| `faces` | adaptive faces, embedded paper, aspect sizing, back labels | 98 | 51 s | face-key-pivot 24 s (with the pressed fronts) |
| `kml` | KML and skin parsing, packaging, keymaps, layouts | 16 | 10 s | keymap-labels 8 s, package-skins 6 s |
| `display` | display rendering: magnify, DM style, paused display, the review renderer, Panamatik LP, the default faces | 59 | 35 s | panamatik-lp-2 21 s, display-magnify 15 s |
| `peripherals` | HP-IL, the HP-41 host clock, infrared, thermal printers, paper, timers, real-time speed | 21 | 41 s | hp41-host-clock-cx 35 s, hp41-hpil-virtual 25 s |
| `core` | everything else: emulation core, assemblers, ROMs, debugger, state, modules, per-model checks, policy | 166 | 33 s | hp95c-oh 18 s, hp95c-handbook-display 10 s |

With `-DNP_RELEASE_TESTS=ON` there are 28 more entries, the release-only batches (label `release`, 356
cases). The largest is card-corpus-release, the sampled programs of the card collections (228 cases).

Recompute the table with `ctest -N -L <area>` for the entries and a `ctest -L <area> -j4` run of each for the
times.
