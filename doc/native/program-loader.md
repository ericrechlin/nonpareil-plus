# Program listing loader

Program Memory and the Program Library share a keyboard loader. On keyboard models it
enters steps through the calculator firmware, checks the program display as each step
is entered, then reads back the listing. See the [Program Memory guide](program-memory.md)
for importing and applying listings. The core loader is in `native/program_loader.c`.

## Supported models

| Model | PRGM mode | CLEAR PRGM | To step 0 | SST | Steps | Pacing: fastest accepted → shipped (hold / gap, cycles) |
|---|---|---|---|---|---|---|
| 25, 25C | switch | f PRGM | GTO 00 (RUN) | SST | 49 | 8 / 331 → 32 / 1000 |
| 29C | switch | f PRGM | GTO . 00 (RUN) | SST | 98 | 8 / 580 → 32 / 1750 |
| 19C | switch | f PRGM | GTO . 00 (RUN) | SST | 98 | 8 / 737 → 32 / 2250 |
| 33E, 33C | switch | f PRGM | GTO 00 (RUN) | SST | 49 | 8 / 471 → 32 / 1450 |
| 34C | switch | f PRGM | h RTN (RUN) | h SST | shared | 8 / 486 → 32 / 1500 |
| 38E, 38C | g P/R | g CLP | g GTO 00 (RUN) | g SST | 99 | 8 / 371 → 32 / 1150 |
| 55 | switch | none (see below) | GTO 00 (RUN) | SST | 49 | 8 / 267 → 32 / 850 |
| 10C | P/R | f PRGM | GTO 00 (RUN) | SST | 79 | 32 / 736 → 128 / 2250 |
| 11C | g P/R | f PRGM | GTO . 000 | SST | shared | 32 / 946 → 128 / 2850 |
| 12C | f P/R | f PRGM | g GTO 00 (RUN) | SST | 99 | 32 / 757 → 128 / 2300 |
| 15C, 15C-192 | g P/R | f PRGM | GTO CHS 000 | SST | shared | 32 / 983 → 128 / 2950 |
| 16C, 16C Extended | g P/R | f PRGM | GTO . 000 | SST | shared | 32 / 1093 → 128 / 3300 |
| 67 | switch | f CL PRGM | h RTN (RUN) | SST | 224 | not calibrated → 2000 / 20000 |
| 95C | switch | g CLEAR A–D (all four) | GTO . X (PRGM) | SST | 200 (shared, per program A–D) | 8 / 1311 → 32 / 4000 |

- "Shared" means program memory competes with storage registers. The loader does
  not check a length there; the calculator's own readback catches an overflow.
- Not supported:
  - Models that are not programmable: 21, 22, 27, 31E, 32E, 37E, 35, 45, 70, 80,
    91, 92, 10 and 01.
  - The HP-41: it uses modules and `.raw` user code.
  - The 65: no Users' Library Solutions book exists for it, and its pacs are cards.
- **HP-67 and HP-97** (the Users' Library Solutions books): the 97's
  lower keypad prints and shows negative keycodes (`-21` ENTER, and `16-55` after
  f, read as `16 -55`). The books print each program as written on a 67 or a 97;
  `tools/hp6797_keycodes.py translate` rewrites a listing for the other model with
  `pacs/manual-transcription/hp67-hp97-keycodes.tsv`, which `tests/hp6797_keycodes.c`
  derives from both ROMs (the same instruction is the same program-memory byte on
  both; CTest `hp6797-keycodes` regenerates it). Pacing is the card-stamping
  harness's (tools/stamp_card.c), not yet calibrated: there is no full-memory
  67/97 fixture yet.
- **HP-95C** (the Applications book, 225): program memory is 200 steps
  shared by four programs A, b, C, d, each numbered from its own 001, and the
  program display prefixes the program's letter (`A-001`). A listing's step
  numbers can carry that letter (`A-001`). A listing that uses multiple
  programs gives each slot one contiguous block beginning at step 001.
  Plain numbers continue the current slot, or use A if the listing names
  no slots. Clear-first loading clears all four slots with g CLEAR A–D
  once, then keys and reads back each block at its own marker. GTO . X
  (PRGM) goes to program X's marker. The display's JUMP codes give the
  target program's letter and label (`62 63 b5`, b and d lower case).

**Pacing.** The calculator runs flat out inside the call, not in real time, and
each key gets a measured hold and gap.
- `np-program-loader-test --calibrate` finds the shortest hold, then the
  shortest gap, with which each model's **full-memory program** still loads
  and verifies. That program fills program memory with multi-key steps (`STO 1`,
  `STO + 3`, `RCL 2`, `+`, and GTO with its operand, each where the model
  accepts it). Full memory is the worst case: storing a step gets slower as
  memory fills, because the 34C, 38E and Voyagers move registers to make room.
  The first calibration used a 4-step program, and it gave the 34C a gap
  that lost a key on real application-book programs.
- The shipped values are about 4× that hold and 3× that gap, the same idea as
  the Windows paste pacing. For the 15C-192 and 16C Extended,
  the full-memory program stops at the loader's 512-step limit.
- The loader also waits up to one emulated second for the program display after
  each step, because the 16C blanks its display briefly after ENTER.
- Measured on the Linux test host (busy at the time): 49 HP-25 steps load and
  verify in 8–31 ms, and 200 HP-15C steps in 120–270 ms.

## Legacy listing format

For the format written by Program Memory, see [Nonpareil program listings](program-listing-format.md). Legacy listings use UTF-8 text with one program per file:

```
model: 25
title: Increase in volume of a spherical balloon
source: HP-25 Owner's Handbook, 00025-90001 Rev. H (October 1977), page 80
source: https://literature.hpcalc.org/community/hp25-oh-en.pdf (PDF page 84)
01  ENTER       31
02  3           03
03  f y^x       14 03    # cube the new diameter
07  STO + 1     23 51 01
```

**Headers**
- `model:` is required and must come before the steps. It is the KML model id
  (`25`, `29c`, `15c`, ...).
- `title:` is optional.
- `source:` is optional, repeatable and kept verbatim (archive URL, SHA-256,
  member name, book and page).
- `#` starts a comment, including a trailing comment on a step line.

**Step lines**
- Step number (optional), mnemonic (informational) and keycodes.
- Separate the columns with **two or more spaces or a tab**.
- **Step numbers**, when present, must run 1, 2, 3 ... . A dash or point after
  the number is allowed (`07-`, `7.`).
- **Keycodes are authoritative.** They are the codes the handbook and the
  calculator's program display show:
  - row/column key codes (`23`, `51`);
  - `0n` or `n` for digits;
  - `.n` for a digit after the decimal point (Voyager `STO .1`);
  - `A`–`F` for 16C hex digits.
  - Voyager comma style (`42,21,11`) and Woodstock spacing (`23 51 01`) both
    parse.
- **Step operands.** On the 25, 33E, 38E, 10C and 12C, the operand of GTO (and
  GSB) is a step number and is typed digit by digit. On the 19C and 29C, GTO
  takes a label, so `13 01` is GTO, then the 1 key.
- **HP-15C USER mode:** a trailing `u` (`44,15,u`, uSTO E) marks a matrix
  STO or RCL keyed in USER mode, which advances the row and column indices.
  The loader turns USER on (f USER, which records no step) for such steps and
  off for the others, and the program display shows them with a raised u
  instead of the hyphen (`016u 44 15`), which the readback checks. Other
  models refuse a `u` step.
- **Extended memory:** a `15c-192` (or `16c-extended`) listing is offered only
  to that model; a plain `15c` listing also loads on the 15C-192.
- **HP-55:** every keystroke is its own step, so each line has one keycode.
  A digit key displays as two digits (`02` is the 2 key), and GTO with its
  two-digit address is one step displaying `-nn` (the books' DISPLAY column
  prints both, as "05. -00").
- **Mnemonics** are not used to key anything. They appear in reports so a
  failure can be matched to the listing by eye.

## What loading does

1. **Translate.** Every step is converted to keys before the calculator is
   touched. Unknown keycodes, out-of-sequence step numbers, a model mismatch,
   or more steps than the model holds are refused here.
2. **Get ready.** Press ON if the display is blank and clear an error display.
   Switch to PRGM mode and go to step 0, with CLEAR PRGM first if the user
   agrees. Without clearing:
   - Voyagers insert the program at the top.
   - Woodstock and Spice models overwrite from step 1.
3. **Key in each step.** After each step, the calculator's program display must
   show the next step number and exactly the listed codes.
4. **Read back.** Return to step 0 and SST through the whole program, comparing
   every step again.
5. **Finish.** Back to RUN mode at the top of program memory.

The report gives the status, a plain message and the counts. It names the first
bad step and its listing line, and gives the readback as `nn  codes` lines in the
listing's notation, so a failed load diffs line by line against the listing.
Codes compare by value: `03` equals `3`.

**The readback reads the calculator's program display, through the firmware.**
That is the same thing a user checks by hand, and it works the same way on every
model. A listing step that the firmware stores differently from how it is
written fails. An example is `GTO 99` on the HP-25, which the firmware ignores.

`np_program_readback(a, steps, out, size)` runs the same readback on its own,
for whatever is in program memory: a keyed-in listing, a restored state, or
registers written directly. The Teenix application-book import uses it to turn
program-memory dumps into listings ([pacs/programs-teenix](../../pacs/programs-teenix/README.md)).
It returns the steps read, fewer when the display shows no further step, or -1
when it cannot reach PRGM step 0 or the calculator pauses while reading. The
loader test checks that it reproduces each fixture's load readback byte for byte.

**HP-55.** The calculator has no CLEAR PRGM key. When replacing a program, the
loader writes and verifies GTO 00 in every unused step, matching the contents
of program memory at power-on. Choosing **Key in at the top** in the Program
Library keeps the existing steps beyond the end of the listing.

### Cross-model Program Library loads

Choose **Show programs for all models** in the Program Library to select
a listing written for another model. For text listings, the library matches
the source command and operands against the target's stored-command catalog.
It combines separate HP-55 prefixes and operands when it reads a listing
and expands commands into separate steps when the HP-55 stores them that way.
Absolute branches follow the translated step numbers when stored-step
counts change, including targets beyond the end of the listing. Branch
operands that name labels and those that address a physical step remain
distinct. A branch into an operand within a merged command is refused when
the destination stores that operand in the command's own step.

The library checks every command before changing calculator state. If the
target has no equivalent, the result identifies the instruction and its
source step. A successful load confirms the calculator stored the translated
commands. Program behavior can differ, for example when the models keep
their statistics in different registers.

The existing HP-19C/29C and HP-67/97 stored-byte conversions still apply where
available. The HP-25/25C to HP-29C conversion can also adapt the exit and
retain source step numbers. For that conversion, choose **Clear** when
asked and start with `R/S` from step 00. The target uses all 98 steps so
its exit stops at the top of memory. If a model-specific conversion cannot
handle a listing, the library tries the shared command map.

The ROM sweeps in `tests/hp6797_keycodes.c` regenerate both TSV files in
`pacs/manual-transcription`. Run `python3 tools/hp6797_keycodes.py header` after
updating either table. The manual listing loader keeps its existing model
requirements. HP-41 RAW files keep their HP-41 import path.

## Keystroke scripts (published examples)

`np_script_run()` checks the examples printed beside a program:

```
model: 15c
source: HP-15C Owner's Handbook, pages 15-16
keys: 300.51 f A  => 7.8313
keys: 1050 f A    => 14.6385
wait: 2
```

- `keys:` presses keys in RUN mode:
  - Numbers are typed digit by digit (`-5` keys 5 then CHS).
  - `#nn` is a keycode.
  - Any other word is a key legend from the shared keyboard map: `ENTER`,
    `R/S`, `CHS`, `f`, `g`, `x<>y`, `sqrt` and ASCII aliases, or a label letter
    (`A` on the 11C, 15C and 16C).
- `=> text` compares the trimmed display once the program has stopped: it
  passes only when the display shows the text **unchanged for 1.5 emulated
  seconds**, within 30 seconds. A value shown only during a PAUSE (about one
  second), or briefly before the program's last steps, does not match, so the
  next key cannot land on a still-running program. Runs of spaces count as
  one, so the book's `1.23 04` matches the display's `1.23   04` (the
  exponent field is spaced out); digits always compare exactly.
- `wait: s` runs the calculator for s emulated seconds.
- `print: text` compares the **next printed line** (HP-19C, and any model
  whose printer the paper view draws as text) with the text. Lines are taken
  in order, starting with the first printed after the script began. Blank
  paper advances are skipped. The check waits up to 30 emulated seconds for
  the line. Both sides are trimmed, and runs of spaces count as one, so
  `print: 5.00 ***` matches the printed `5.00     ***`. Printer symbols read
  as the book prints them: `ENT↑`, `X⇄Y`, `Σ+`, `√`, `÷`, `×`, `x̄`, `≠`, `≤`,
  `→`, `⁻¹`, `²`. A character that does not decode is `#`, and a line of
  graphics is `(graphics)`.
- `stop: [KEY]` (KEY defaults to R/S) stops a running program the way a
  person does: it holds the key until the display has stayed unchanged for
  1.5 emulated seconds (a PAUSE loop keeps changing it), up to 30 seconds,
  then releases it. A short press can be missed while a program runs: the
  29C, for example, takes a key that lands during a PAUSE as data. Use it
  only while a program is running; on a stopped calculator, R/S would start
  the program.
- `switch: S P` sets switch S to position P, numbered as in the model's KML.
  For example, `switch: 2 1` puts the 19C's print mode in TRACE (0 MAN,
  1 TRACE, 2 NORM). Scripts start in the calculator's power-on positions,
  which is MAN on the 19C.

## Tests and evidence

**`program-loader` (CTest, `tests/program_loader.c`)**
- **Every supported model** (17 variants) loads and verifies `1 ENTER 2 +`,
  built from its own key table.
- **GTO operands** written as the program display shows them (`13 01`, and
  `25 7 01` on the 38E, where GTO is g then the 7 key) load and verify on the
  25, 33E, 38E, 10C and 12C.
- **Full memory** (CTest `program-loader-full-memory`): every supported model
  loads and verifies its full-memory program at the shipped pacing, so a gap
  that is too short fails loudly.
- **Spacing:** on the 33E, SCI 2 of 12345 (`1.23   04`) matches `=> 1.23 04`
  but not `=> 1.2304`.
- **Stop:** a 29C loop of `1`, PAUSE stops with `stop:` after any wait from
  0.3 to 4.0 s, and the next key is taken normally.
- **Print checks:** in TRACE, the 19C's `2 ENTER 3 + 4 x⇄y` prints and
  matches `2.00 ENT↑`, `3.00 +`, `5.00 ***`, `4.00 X⇄Y`. A wrong printed value
  fails, and an unknown switch is refused.
- **Strict checks:** on an HP-25 program `1 PAUSE 2`, `R/S => 1.00` (the
  PAUSE value) fails and `R/S => 2.00` (the stopped display) passes.
- **Handbook programs** typed in from the owner's handbooks, with the page cited
  in each file under `tests/fixtures/programs/`. All load and verify, and their
  printed examples give the published results:

  | Program | Handbook | Steps | Examples |
  |---|---|---|---|
  | `hp25-balloon` | HP-25 OH page 80 | 11 | page 81: 30 ENTER 35 R/S = 8312.13 |
  | `hp25-squares` | HP-25 OH page 89 | 8 | loads `STO + 1` (23 51 01) and `GTO 03`; not run |
  | `hp33e-balloon` | HP-33E OH page 34 | 12 | page 35: 8,312.1306 |
  | `hp11c-heat` | HP-11C OH page 12 | 9 | page 13: seven values, 141.0000 to 282.0000 |
  | `hp15c-eiffel` | HP-15C OH page 15 | 9 | pages 15–16: six values, 0.6389 to 20.2031 |

- **Refusals:**
  - `GTO 99` on the HP-25 loads differently, so it is reported as a mismatch.
  - Out-of-sequence step numbers and unknown keycodes are refused before any
    key is pressed.
  - The wrong model, 50 steps on the HP-25, and a paused calculator are all
    refused.
- **Speed:** 49 steps on the HP-25 and 200 on the 15C, timed.

## Program Library

HP's application books, as Teenix's transcriptions checked against them
([pacs/programs-teenix](../../pacs/programs-teenix/README.md)), ship as a
library of listings: 23 books, 462 listings (HP-25 Applications; the ten
HP-19C/29C books, each for both models; five HP-33E, three HP-34C and four
HP-38E books).

- **Manifest.** `tools/program_library.py` generates `programs/library.xml`
  and stages the listings beside the calculators (`prepare_models.py` does
  this and records each file's SHA-256 in `models.json` as
  `program_library`). Per book: title, HP part number and edition as
  printed, the credit "HP program; transcribed by Teenix", Teenix's archive.
  Per program: model, title, listing, SHA-256, the worked example's book
  page, the stored step count, and a note where the listing is not Teenix's
  dump as is (corrected from HP's printed listing, HP's printed listing in
  place of a dump that differs, or HP's revised edition). Test variants
  (`-example`) and dumps that a `-book` listing replaces are not offered.
- **Step counts.** Every listing carries its stored step
  count, the unit the books themselves count, so the user can see whether a
  program fits the calculator's program memory (the 25's 49 steps, the
  19C/29C's 98, the 67/97's 224). The count is the parser's own count of
  the listing's step rows, and the `program-library` test re-verifies it
  twice: every entry's manifest count equals the parsed listing's row
  count, and every sample the calculators key in reports the same
  `steps_loaded`. An HP-41 RAW entry counts what the HP-41 counts - bytes,
  with the SIZE its example sets in registers - so the frontends list
  "N bytes" for those and "N steps" for listings, each in its own unit.
- **Packages.** The Windows ZIP (`programs\` beside `nonpareil.exe`), the
  Web ZIP (`programs/`) and the APK (`assets/programs/`) carry it; the
  packagers and `verify_android_assets.py` refuse a missing, stale, altered
  or padded library.
- **One parser, two checks kept apart** (`native/program_library.h`). The model check (`np_program_library_offers`) decides
  what a calculator is listed: the loader accepts its listing on the model
  (`np_program_model_accepts`, the rule `np_program_load` applies), so the
  19C sees the 19C listings, the 29C the 29C ones, the 25 and 25C the
  HP-25 book, the 33E and 33C the 33E books, the 38E and 38C the 38E books,
  and every HP-41 sees the HP-41 RAW programs.
  Capacity (`np_program_library_capacity`) never hides an entry. Until 0.66
  a program too large for the calculator was left out of the list, which
  hid 151 of the 433 HP-41 programs from a bare 41C at SIZE 000. It is
  listed, with what it lacks:
  - An HP-41 RAW program is measured in bytes against the room the HP-41
    has now (`np_hp41_room_for`: its memory modules, its SIZE and the
    programs already in it), which is the import's own check. The row says
    "needs 94 more bytes"; the reason says whether a smaller SIZE (which
    one) or removing programs frees them, or whether even an empty memory
    at SIZE 000 could not hold the program, and then, on a 41C, to plug in
    HP 82106A memory modules. A 41C powers on with SIZE 017 and a 41CV
    with SIZE 273 (322 bytes for programs), a 41CX with SIZE 100 (1533
    bytes): until SIZE is lowered, 167 of the 433 programs on a 41C or
    41CV and 4 on a 41CX say what they need. A program that fits while
    its example's SIZE would not is listed as fitting, with that said.
  - A listing the calculator's own model stores is measured in steps
    against a fixed program memory (the 25's 49, the 19C's 98 ...).
  - Nothing is claimed where the room cannot be measured: a model whose
    program memory is shared with its registers (34C, 11C, 15C, 16C), or
    a listing translated from another model. Those load as before.
  Loading checks the listing's SHA-256 against the manifest first, and
  refuses an entry the calculator cannot hold with that same reason before
  anything changes; every frontend shows the reason instead of its question.
- **Windows.** Tools > Program Library (offered only on loader models):
  book, then program (title, size - steps or bytes -, example page, a tag
  for corrected listings, and "needs 94 more bytes" after a program the
  calculator cannot hold), details (book, part number, edition, page,
  steps or bytes-and-SIZE, credit, source, note, the reason), Load, which
  asks the CLEAR PRGM question and reports the loader's verification. The
  status line counts the programs too large for the memory as it is, and
  the list is read again after every load (the room changed).
- **Tests and evidence.** CTest `program-library` checks the manifest, release
  guard, model check and refusal cases on a freshly staged library, among
  them a listing declared too long for an HP-25: listed with the steps it
  lacks, refused before any key. `program-library-41-memory` checks every
  RAW program's capacity against the import's own verdict on a 41C with
  0 to 4 memory modules, a 41CV and a 41CX, at SIZE 000 and at every SIZE
  a book's example sets, and the loads: refused with the calculator
  unchanged, imported, then refused again once the room is taken.
  The ROM checks use the prepared library that the catalog test compares
  with the current source. Run the catalog and one shard in 32 of the
  keyed and HP-41 RAW loads and of the HP-75 examples with
  `ctest --test-dir build/native-small -R '^program-library(-rom)?$'`.
  With `-DNP_RELEASE_TESTS=ON`, `program-library-rom-release` adds the
  remaining loads and examples.
  The browser checks run in `tools/test_web_program_library.py` (the
  bridge: a 41C, 41CV and 41CX list every program with what it lacks, one
  imports, one is refused unchanged) and `tools/test_web_program_library_page.py`
  (the page: the tags, the refusal before the question, the list read again
  after an import, the tags following the model); the Android checks in
  `tests/android/ProgramLibraryTest.java` (`build_program_library_test.py`);
  the Windows checks in `tools/windows-runtime/test_windows_program_library.ps1`.
  Evidence

### Attribution

Every entry's credit comes from the manifest's book credit and is shown as
the Credit line; Win32 and Android never appended anything else. The web's
detail view appended "As transcribed by Teenix" to **any** entry without a
note - correct only for the Teenix books. Recounted against the generated
manifest at the fix: 519 of the 2009 rows carry no note, 96 of them in the
nine books with other credits (hp11c-solutions 36, hp12c-realestate 13,
hp12c-solutions 23, hp15c-applications 17, hp15c-aviation 1 (Geoff
Quickfall), hp15c-stopwatch 1 (Pepin Torres), hp12c-black-scholes 1 (Peter
Carr; packaged by Tony Hutchins), hp16c-ieee 2, ul6797/photo 2) - all 96
were miscredited by the web fallback and none by Win32. The fallback is
gone: an entry without a note shows no transcription line, and the Credit
line names each book's own transcriber. The one book with no source URL
(ul41/appliedstat1 - the English scan is not public) is by design
and was left as is.

## Hooks for the web and Android owners

**Web (`native/web.c`):**
- `npw_program_supported()`
- `npw_program_load(text, clear)`, which returns the message
- `npw_program_status()`, the `NP_PROG_*` status
- `npw_program_readback()`

Program Library (put the packaged `programs/` tree into the virtual
filesystem first):
- `npw_program_library_open(path)`, which returns the number of listings
- `npw_program_library_json()`, the books and listings the current
  calculator's model accepts, whatever their size:
  `{"model","books":[{"id","title","part","edition","credit","source",
  "programs":[{"index","title","model","page","remark","note","format",
  "size","modules","steps","bytes","room","lacking","row","capacity"}]}]}`:
  `room` is what the calculator has for the program now (bytes on an HP-41,
  steps on a model with a fixed program memory, -1 when not measured),
  `lacking` what it needs beyond that (0: it fits; -1: not measured), and
  `row` ("needs 94 more bytes") and `capacity` (the reason in full) are what
  the list shows and what Load answers.
- `npw_program_library_load(index, clear)`, which returns the message;
  status and read-back as above. A listing for another model is refused.

**Android (`native/android.c`, `MainActivity`):**
- `programLoad(handle, text, clear)`, which returns the message
- `programStatus()`
- `programReadback()`, the calculator's readback for the last load
- Program Library: `programLibraryOpen(path)` (a filesystem copy of
  `assets/programs/library.xml` with the listings beside it),
  `programLibraryJson(handle, library)` (the JSON above),
  `programLibraryLoad(handle, library, index, clear)`,
  `programLibraryClose(library)`; declared in `MainActivity`.

All hooks run synchronously on the calling thread. The listing hooks also support automated tests.

The page's **Program Library** is in the Files tab on loader
models. It works like the Win32 window: book, then program (title, size,
example page, `*` for a corrected listing, and "needs 94 more bytes" for a
program the calculator cannot hold now), then the details (book, HP part
number, edition, page, credit, source, note, the reason). Load asks the
CLEAR PRGM question and shows the loader's message, plus the readback when
the load fails; on a program the calculator cannot hold it shows the reason
instead, before the question, and fetches nothing. The page fetches
`programs/library.xml` once and opens it with
`npw_program_library_open`. It fetches a listing only when it is loaded; the
path comes from `npw_program_library_file(index)`, and the core checks the
listing's SHA-256 before keying it in. What each program lacks is read again
whenever the library is shown and after every load (an HP-41's room changes
with SIZE and with every import).
`tools/test_web_program_library_page.py` covers the following:
- the 29C sees its 10 books;
- Roulette's details and correction note are shown, and the listing is keyed in and verified;
- Cancel keys nothing;
- the 19C sees only its 136 listings;
- an HP-25 listing is keyed in at the top;
- a 41C lists all 433 HP-41 programs, each one it cannot hold tagged with
  the bytes it needs and the reason in the details;
- Load on one of those is refused with the reason before any question and
  fetches nothing; a program that fits is imported, and the list then says
  again what each program lacks;
- a 41CV (SIZE 273) and a 41CX (SIZE 100) list every program, each one the
  SIZE leaves no room for saying which SIZE would, and the 19C's listings
  carry no tag;
- the 15C sees its own listings;
- `library.xml` is fetched only once.
