# Pac card tests: exact fast-forward through idle loops

Clinical and the other HP-67/97 collections now use
[`tests/pac_outputs.c`](../../tests/pac_outputs.c) (`np-pac-outputs`).
Run `ctest -R '^card-output-clinical$'` for the Clinical sample, source
checks and deliberately incorrect outputs. The release run adds the
other programs. The measurements below retain the original binary names.

The `card-output-*` (108) and `card-stamp-*` (199) tests replay the HP-67/97
application pac examples on the emulator. (They now run as one batch per
collection: the first program of each by default, every card in the
release-only `card-corpus-release`. `python3 tools/ctest_batch.py
<build>/ctest-batches/<batch>.tsv --only <regex>` runs single cases.) They were 73 % of the suite's CPU
time.

## Where the time went

Profiling `card-output-survey-SU01.outputs-97` (`perf record`, MinSizeRel)
showed 99 % of the time in the emulator itself:
- `woodstock_execute_cycle` 28 %;
- chip events and display scan 30 %;
- the rest in the CPU, printer and card-reader event functions.

ROM loading, setup and I/O were negligible. The cost is the number of cycles
emulated, and most of them were spent waiting:
- every `observe` in a `.outputs` plan runs 50 000 windows of 1000 cycles
  (50 million cycles) after its key, whether or not the program has long
  stopped. SU01 alone has 54 of them;
- the `.examples` scripts wait fixed cycle counts: 200 000 after each key,
  100 000 before each `expect`, and `wait` commands of up to 100 million.

A stopped HP-67 or HP-97 sits in its key-wait loop. On the 97 that loop is 25
instructions.

## The fix: skip whole periods of a proven loop

[`tools/exact_advance.h`](../../tools/exact_advance.h) takes a snapshot of the
complete machine state:
- every register of every chip and all RAM;
- the display segments, paper and card-reader status;
- the woodstock display scan state the CPU keeps outside its registers.

It then steps one cycle at a time until that state recurs, with the display,
paper and card unchanged on the way. Without input the machine is
deterministic, so it repeats with that period P, which is 350 cycles on an idle
HP-97 and 112 on an idle HP-67 (display scan included). Advancing R more cycles
therefore ends in the same state as advancing R mod P.

- `np_exact_advance(a, n)` replaces every fixed advance of 10 000 cycles or
  more in `tools/stamp_card.c`, as `sim_advance(a->sim, n)` did before. While
  the calculator is busy it only looks for a loop now and then, at
  exponentially wider intervals.
- In `tests/pac_outputs.c` the observation loop keeps its 1000-cycle sampling.
  Every 50 samples it looks for a loop inside that window. Once one is proven,
  the remaining samples could only repeat the current display, so it skips them
  exactly and ends where 50 000 windows would.

Nothing a test checks changes: the same displays, paper rows, registers and
results are produced at the same cycles. Only fewer cycles are emulated.

## Equivalence and measurements

Baseline: the unchanged tools, same commit, same prepared calculators.
Change: this branch. Both ran `ctest -j8` on the same machine under
`flock /tmp/np-fullsuite.lock`, with other sessions' load present (load
average about 8–23 for the baseline and 18–36 for the change).

| Group | Tests | Baseline CPU (user+sys) | Baseline wall | Change CPU | Change wall | CPU saved |
|---|---|---|---|---|---|---|
| card-output-* | 108 | 1821 s | 240 s | 20.5 s | 5.1 s | 98.9 % |
| card-stamp-* | 199 | 745 s | 150 s | 79.0 s | 11.6 s | 89.4 % |
| Both | 307 | 2566 s | 390 s | 99.5 s | 16.7 s | 96.1 % |

Equivalence:
- **Tests:** all 307 pass in both runs.
- **Test output:** every test's output is identical (ctest's log, with timing
  lines and the folder removed).
- **Evidence files:** all 1181 files the output tests write under
  `pac-output-evidence/` (the sampled display traces with their cycle numbers,
  and the HP-97 paper images) are byte-identical.

  A first version that left out the display scan state ended in the same
  registers. Its traces still differed in 556 files, in the half-drawn
  displays sampled while a program runs, because the scanner's phase
  differed. Adding that state made every file identical.

Mutation spot-check, three pacs:
- **SU01** (surveying): an HP-67 display value changed in `SU01.outputs`.
  `card-output-survey-SU01.outputs-67` fails with "HP67 ordered pause displays
  0/1".
- **NAV05** (navigation): an `expect` changed in `NAV05.examples`.
  `card-stamp-nav-NAV05`, `card-nav-NAV05-67` and `card-nav-NAV05-97` fail with
  "HP-97 expected 0.1, observed 0.0: FAIL".
- **GM12** (games): an HP-97 paper row changed in `GM12.outputs`.
  `card-output-games-GM12.outputs-97` fails with "PAPER expected [4.05***],
  observed [4.04***]: FAIL".

Each fails under its own test name, naming the program, as before.

## Limits

- **Architecture:** only the woodstock architecture (HP-67, HP-97) is
  fast-forwarded. On any other, `np_exact_advance` advances plainly.
- **Recurrence only:** a loop is skipped only when its state recurs within 4096
  cycles (1000 inside an observation window). Anything longer, such as a
  blinking error display, simply runs in full.

## card-mnemonic-table, card-clinical-output-* and card-printback-* (2026-11-15)

These run in the default tests: card-mnemonic-table as its own entry, and the
printbacks and clinical outputs as batches (`card-printback-<collection>`,
`card-output-<collection>`), the first pac of each collection by default and every
pac in the release-only `card-corpus-release`. They used the same harness but had kept plain `sim_advance`:
- `tests/pac_listing_print.c` (`np-pac-listing-print`) ran a fixed 40M cycles
  after PRINT: PRGM. `card-mnemonic-table` runs it for 285 candidate key
  sequences, and the 68 `card-printback-*` tests run it once per pac. It now
  uses `np_exact_advance(a, 40000000)`.
- `tests/clinical_outputs.c` (`np-clinical-outputs`, the 6
  `card-clinical-output-*` tests) had the same 50 000 × 1000-cycle observation
  window as `tests/pac_outputs.c`. It now uses the same proven-loop skip.

Nothing else changed. The checks, sampling, assertions and messages are the same.

Measurements. Baseline: the unchanged binaries (copied aside), same commit, same
prepared calculators, same machine, with other sessions' load present.

| Run | Baseline CPU | Baseline wall | Change CPU | Change wall |
| --- | --- | --- | --- | --- |
| 285 mnemonic-table candidates (8 at a time) | 1131.7 s | 239.4 s | 24.1 s | 11.6 s |
| 6 card-clinical-output-* (8 at a time) | 123.0 s | 68.4 s | 0.8 s | 0.7 s |
| `ctest -j8` on all 75 tests using the two binaries | 1559.5 s | 207.6 s | 53.2 s | 13.3 s |

Equivalence:
- **Mnemonic table:** for every one of the 285 candidates, the exit code, stdout,
  stderr and decoded PRINT: PRGM text are byte-identical. So is the table, which the
  test compares with the committed `hp97-mnemonics.tsv`.
- **Clinical outputs:** all 45 files are byte-identical: the 6 full logs, the 13
  paper images (`*-paper.pbm`) and the 26 sampled display traces with their cycle
  numbers.
- **Printback:** each of the 68 `card-printback-*` tests prints the same output (from
  ctest's LastTest.log, compared per test).
- All 75 tests pass with both binaries.

Mutation spot-checks. Each was run with the baseline and the changed binaries and
gave identical results:
- **Mnemonic table:** `%` mapped to the wrong key in `hp97-mnemonics.tsv`.
  `card-mnemonic-table` fails (the regenerated table differs).
- **CL01, HP-67 display:** a display value changed in `CL01.outputs`.
  `card-clinical-output-CL01-67` fails with "HP67 ordered pause displays 1/2".
- **CL04, HP-97 paper:** a paper row changed in `CL04.outputs`.
  `card-clinical-output-CL04-97` fails with "PAPER expected [1.79***], observed
  [1.78***]: FAIL".
- **SU01 printback:** `CLRG` mapped to CLX's key in the mnemonic table.
  `card-printback-survey-SU01` fails with "MISMATCH step 002 transcribed CLRG
  printed '002 CLX -51'". (A changed step in the transcription itself still passes:
  the check keys what is transcribed, by design.)

