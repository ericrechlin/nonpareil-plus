# HP application-book programs for the program loader (Teenix transcriptions)

Open **Program Memory**, choose **Import…**, then choose **Apply** to load
one of these files. The calculator's keyboard loader reads every step back.
The programs are Hewlett-Packard's; Teenix transcribed them
([sources](../sources/teenix-books/README.md)).

## How a listing is made and checked

`tools/teenix_books.py` decodes each `.pgf` dump (XOR 0x55 envelope, one line
of 14 nibbles per program register), writes the registers into a freshly
powered calculator, and reads the program back **through the calculator's own
program display**. Those keycodes are the listing; no opcode table of ours is
involved. Each listing records the archive URL and SHA-256, the member and its
SHA-256, and the book.

Each listing is then keyed in with the program loader (CLEAR PRGM first) and
must leave program memory **exactly equal to Teenix's dump**. CTest
`teenix-<book>` regenerates every listing from the bundled archive, requires it
to equal the committed file, and repeats that key-in check.

## Status

| Book | Programs | Keyed in to the exact dump | HP's printed listing | Published examples |
| --- | ---: | --- | --- | --- |
| HP-25 Applications Programs (`hp25-applications`) | 55 | **55/55** | **55/55 compared step by step: identical**, except one misprint in the book (below) | **55/55 programs, 337 checks pass** (CTest `teenix-hp25-applications-examples`) |
| HP-19C/29C Applications Book and nine Solutions books (`hp19c29c-*`), each in `29c/` and `19c/` | 135 programs + one 19C-only | **271/271 listings** (each 29C dump read back on the 29C and on the 19C, plus the 19C-only Direct Reduction) | **135/135 compared** with HP's printed tapes: 120 identical, **15 corrected** (below) | **29C: 134 programs, 1,138 checks pass** (CTests `teenix-hp19c29c-<book>-examples`); Moon Rocket Lander has no worked example; **19C: 135 programs, 3,313 checks pass** (CTests `teenix-hp19c29c-<book>-examples-19c`), 2,178 of them lines of HP's printed 19C tapes in 98 programs, with no line differing from the book (per-book reports `hp19c29c-verification/report-19c-tapes-*.md`) |
| HP-33E Applications (`hp33e-applications`) | 12 | **12/12** | **11/12 match HP's book**: 9 identical to the 1978 edition; 04 Biorhythms and 05 Moon Landing are the 1979 edition's revised programs (00033-90067), identical to it and named so in their listings. **01 Plotting/Graphing: Teenix's dump has the digit 4 at step 16 where both editions print RCL 4**; load `01 Plotting Graphing-book.txt` (HP's step restored) | **12/12 programs, 109 checks pass** (Plotting/Graphing on its `-book` listing) (CTest `teenix-hp33e-applications-examples`) |
| HP-33E Mathematics (`hp33e-mathematics`) | 15 | **15/15** | **15/15 compared step by step: identical** | **15/15 programs, 75 checks pass** (Newton's Method keys the book's f(x) into the listing in PRGM mode, as its instructions do) (CTest `teenix-hp33e-mathematics-examples`) |
| HP-33E Statistics (`hp33e-statistics`) | 16 | **16/16** | **16/16 compared step by step: identical** | **16/16 programs, 80 checks pass** (CTest `teenix-hp33e-statistics-examples`) |
| HP-33E Student Engineering (`hp33e-student-engineering`) | 14 | **14/14** | **14/14 compared step by step: identical** | **14/14 programs, 61 checks pass** (CTest `teenix-hp33e-student-engineering-examples`) |
| HP-33E Surveying (`hp33e-surveying`) | 14 | **14/14** | **13/14 identical. 12 Elevations: Teenix's dump has − (41) at step 36 where the book prints ÷ (71)**; load `12 Elevations-book.txt` | **14/14 programs, 106 checks pass** (Elevations on its `-book` listing) (CTest `teenix-hp33e-surveying-examples`) |
| HP-34C Mathematics (`hp34c-mathematics`) | 11 | **11/11** | **10/11 match. 01 Linear Equations: Teenix's dump has + (51) at step 59 where the book prints ÷ (71)**; load `01 Linear Equations-book.txt`. Both Differential Equations programs start with an equivalent step shorter than the book's | **11/11 programs, 135 checks pass** (Differential Equations via `-example` listings with the book's functions) (CTest `teenix-hp34c-mathematics-examples`) |
| HP-34C Statistics (`hp34c-statistics`) | 11 | **11/11** | **10/11 identical. 08 t Statistic: Teenix's dump has − (41) at step 48 where the book prints ÷ (71)**; load `08 t Statistic-book.txt` | **11/11 programs, 123 checks pass**; one printed display (`30.00` in SCI 2, which the calculator shows as `3.00 01`) is a book misprint and is not checked (CTest `teenix-hp34c-statistics-examples`) |
| HP-34C Surveying (`hp34c-surveying`) | 7 | **7/7** | **6/7 identical. 04 Bearing Distance Intersections: Teenix's dump has + (51) at step 51 where the book prints ÷ (71)**; load `04 Bearing Distance Intersections-book.txt` | **7/7 programs, 124 checks pass** (CTest `teenix-hp34c-surveying-examples`) |
| HP-37E & HP-38E/38C Lending, Savings and Leasing (`hp38e-lending`) | 6 | **6/6** | **6/6 compared step by step: identical** | **6/6 programs, 17 checks pass** (CTest `teenix-hp38e-lending-examples`) |
| HP-37E & HP-38E/38C Marketing and Forecasting (`hp38e-marketing`) | 17 | **17/17** | **16/17 identical. 01 Simple Moving Average 1 step 36: Teenix's dump has + (51) where the book prints ÷ (71)**; and STO 0 at step 38 (the book's STO m, STO .2 for 12 elements); load `01 Simple Moving Average 1-book.txt` (no published example) | **15 programs with examples, 243 checks pass** (Simple Moving Average 1 and Season Variation 3 have none in the book) (CTest `teenix-hp38e-marketing-examples`) |
| HP-38E/38C Personal Finance (`hp38e-personal-finance`) | 7 | **7/7** | **6/7 identical. 05 Bond Purchased: Teenix's dump has the digit 0 at step 39 where the book prints RCL 0**; load `05 Bond Purchased-book.txt` | **7/7 programs, 94 checks pass** (Bond on its `-book` listing) (CTest `teenix-hp38e-personal-finance-examples`) |
| HP-37E & HP-38E/38C Real Estate and Real Estate II (`hp38e-real-estate`, Teenix's HP33re12) | 6 | **6/6** | **6/6 compared step by step: identical** | **6/6 programs, 49 checks pass** (CTest `teenix-hp38e-real-estate-examples`) |

Until a book's examples run, its listings are not part of a release.

## HP-33E, 34C and 38E books: notes

Books (part number, edition, PDF and SHA-256) are in each listing's `source:`
lines and in `tools/teenix_books.py`. Teenix's archives have no text listings,
so the mnemonic column is empty; the keycodes are what the calculator's own
program display shows. A 33E listing also loads on the 33C, and a 38E listing
on the 38C (same keyboard and program display).

**What "keyed in to the exact dump" compares.** On the 33E every digit of
the seven program registers. On the 34C and 38E a few registers also hold
state that is not program; there only the program digits are compared
(`PROGRAM_DIGITS` in `tools/teenix_books.py`), and every other digit of every
dump register still is:
- 34C register 0x1f, digits 13-3: calculator settings (digit 3 FIX/SCI/ENG,
  digits 5-4 the number of display digits, digit 13 changed by g B). Keying
  a program in never changes them, and Teenix's dumps often hold zeros.
  Digits 2-0, the program extent, are compared.
- 38E register 0x08, digit 2: how many registers are allocated to program
  memory. Keying a listing in allocates what its steps need; a dump can hold
  a larger allocation. The extra registers are still compared in full, and
  hold only the cleared-memory filler (GTO 00), which the listing leaves out.

**Verification reports** (pages, listing comparison, examples, first-run
failures) are in each book's `verification/report.md`. Notes from them:
- 33E Statistics: the book's contents page spells "Corvariance"; the program
  page says "Covariance and Correlation Coefficient" (Teenix: "Convariance").
- 33E Student Engineering, 04 Black Body: the book's comment beside the
  display `5.2687 03` says "5.2698 x 10^3 K"; the display is right (2.8978E3 /
  .55 = 5268.73), and the check uses the printed display. 07 Natural
  Frequency, example 3: the book prints `9.7797`, but example 2 left SCI 4
  set; the script sets FIX 4 first so the display shows the printed digits.

- 33E Applications: Teenix's dumps of 04 Biorhythms and 05 Moon Landing are the
  1979 edition's revised programs (the 1978 edition differs at steps 23/48 and
  15-17); the examples print the same values in both.
- 33E Mathematics, 10 Newton's Method: the book prints the last f(x) as
  `1.3000-09`; the display shows `1.3000 -09` (the exponent field), which the
  check compares; the digits are the book's.
- 38E books: the emulated HP-38E solved i with a payment as Error 3, gave
  0.00 for g ŷ,r, lost the first key after IRR and cleared i when a program
  ran √x, while the 38C (and the 37E, with the 38E's CPU ROM) were right. The
  cause was the emulation of the 38E's ROM bank select, fixed in
  `src/proc_woodstock.c` (`AV_BANK_SELECT_IN_ROM`;
  doc/native/upstream-notes/spice-38e-bank-select.md). Every 38E example now
  runs; none is disabled.

**Teenix dump errors.** Where Teenix's dump differs from HP's printed listing
(`teenix-transcription-notes.md`), the generated listing stays faithful to the
dump, with a header saying not to load it, and the program to load is
`<name>-book.txt`: the same listing with HP's printed step(s) restored, checked
step by step against the page it cites, carrying the book's examples.

**Correction (34C register 0x0f).** de5dc4b7 excluded 34C register 0x0f
from the key-in check as "a data register that program memory skips" and
mapped Teenix's 31 registers to 0x01-0x1f. The map was ours and was wrong:
the dumps hold 0x00-0x0e and 0x10-0x1f (0x0f, a data register, is not in
them). With the wrong map every 34C listing over 105 steps lacked HP's steps
106-112. The firmware was right; nothing is excluded now. Separately, the
emulated 34C's label search missed labels in steps 106-112, 120-126, ...
(even registers below 0x10), an upstream emulation hack fixed in
`src/proc_woodstock.c` (doc/native/upstream-notes/woodstock-p-double-increment.md).
The 34C listings were regenerated and every example rerun.

**Archive name.** `HP33re12.zip` holds HP-38E dumps (model 00038) of the
real-estate books: programs 11-14 from Real Estate Applications and 21-22
from Real Estate II Applications.

## HP-19C/29C books: notes

Teenix's archives hold one 29C dump per program (one finance program also as
a 19C dump). The 19C is a 29C with a printer: the same program memory and
encoding (14 registers, 0x20-0x2d) but its own keyboard. Written into a 19C,
each 29C dump reads back as the same program in 19C keycodes (g LBL 1 is
`15 13 01` on the 29C and `25 14 01` on the 19C), so every book has a `29c/`
and a `19c/` folder of listings, each keyed in to the exact dump. These
archives have no text listings, so the mnemonic column is empty; the keycodes
are authoritative and the books print the names. Cleared memory reads back as
R/S (`74` on the 29C, `64` on the 19C); trailing cleared steps are not listed.

**19C examples.** The books are written for both calculators, so the 19C
scripts are the 29C scripts translated key by key
(`tools/teenix_19c_scripts.py`). Shifted functions follow the key legend on
both keyboards except f on the top row: the 29C's f SST, f GSB, f GTO (FIX,
SCI, ENG) are the 19C's f GSB, f GTO, f SST; g RTN and g LBL keep their keys
(g GSB, g GTO) on both. That table was
derived on the emulated calculators: each 29C f/g key keyed in as a one-step
program, its memory read back on the 19C, and the step named by the 19C's
printer in TRACE mode. The 19C scripts may add only what the printer needs:
the print mode (`switch: 2 P`), `PRTx` presses and `print:` checks of the
book's tape; CTest `teenix-hp19c-scripts` checks that every key and display
check is otherwise the translation of the 29C script. The 19C is slower:
two 29C scripts got longer waits so that the same script fits both.

**Printed tapes.** The Solutions books show the 19C's tape. They are NORM
mode, which prints keys and entries but no results: the owner's handbook says
answers are "not printed unless you press the PRINT x key", and the emulated
19C does exactly that. So each `***` result on a tape after a stop is a PRTx
press, and the scripts press it. The 19C-only Direct Reduction prints its
results with PRTx in the program; its tape (Finance page 2) is checked as the
book shows it.

### Corrections to Teenix's transcriptions

Comparing the readback with HP's printed listings found steps where Teenix's
dump differs from the book. Where the printed step gives the book's published
results, the listing follows HP: the edit is recorded in `CORRECTIONS` in
`tools/teenix_books.py` with the page and the evidence, the corrected 29C
program is keyed in and the resulting program memory is used for both the
29C and the 19C listing (so the 19C gets the same step in its own keycodes),
and the listing's header says what was changed and that it is verified against
the corrected memory. Each was checked on the page image. Thirteen change
published results (the examples fail without them); 01 Quadratic Equation and
10 Queen Board change no result and only follow HP's printed steps; four of
the errors read the printer's slashed zero as 8 (01 Quadratic, 21 Isotope Decay,
07 Isentropic Flow, 02 Internal Rate of Return).

| Book | Program | Edit (29C keycodes) | Evidence |
| --- | --- | --- | --- |
| applications | 01 Quadratic Equation | replace 17: 13 00; replace 30: 15 13 00 | HP's listing (book page 7, PDF 9) has 17 GTO0 and 30 *LBL0 (read at 600 dpi); Teenix's dump uses label 8 instead. Label 0 and label 8 are used nowhere else, so this changes no result; the listing follows HP's |
| applications | 10 Queen Board | replace 79: 13 09 | HP's listing (book page 53, PDF 55) has step 79 GTO9; Teenix's dump has GTO 5, and the program has no label 5. The step is never reached in play (every board square simulated), so this changes no result; the listing follows HP's. GTO 9 may itself be a misprint (steps 82-83 suggest GTO 6) |
| applications | 21 Isotope Decay | replace 2: 23 00 | HP's listing (book page 95, PDF 97) has 01 *LBL0, 02 STO0, 03 RCLi: R0 is the index register; Teenix's dump has STO 8, and selecting a stored half-life by isotope number then gives an error |
| applications | 23 Curve Fitting | replace 21: 12 09 | HP's listing (book page 104, PDF 106) calls the determinant routine LBL 9 after loading four values at steps 17-21, as at 23-27 and 34-38; step 21's digit is faint on the scan. Teenix's dump has GSB 3 (the r^2 routine), with which all four published curve fits fail; with GSB 9 all 20 published values are reproduced |
| civil | 03 Annular Sections | replace 21: 06 | HP's listing (book page 9, PDF 13) has steps 19-23 pi x 6 4 / (pi(do^4-di^4)/64); Teenix's dump has 5 at step 21, and the printed I = 16.15 for do = 4.5, di = 3 needs 6 |
| electrical | 01 Resistive Reactive Circuit | replace 3: 14 63 | HP's listing (book page 4, PDF 8) has step 03 sqrt(x) (14 63) for f = 1/(2 pi sqrt(LC)); Teenix's dump has x^2 (15 63), and the printed 125.82+03 needs sqrt(x); the Student Engineering book's copy of this program has 14 63 |
| finance | 01 Direct Reduction 29C | insert_after 23: 74; insert_after 41: 74; insert_after 46: 74; insert_after 56: 74; insert_after 61: 74; insert_after 65: 74; insert_after 69: 74; insert_after 70: 74; insert_after 71: 74 | HP prints only the 19C listing (book page 4, PDF 8), with the footnote "When using the HP-29C R/S must be used in the place of PRTX and SPC should be deleted"; Teenix's 29C dump deletes the nine PRTX steps (book 25, 44, 51, 62, 68, 73, 79, 81, 83) as well, so GSB 0 runs to the end without stopping. R/S is put back in their places |
| finance | 02 Internal Rate of Return | replace 35: 23 00 | HP's listing (book page 7, PDF 11) has step 35 STO0 (the printer's slashed zero), resetting the index register; Teenix's dump has STO 8, and the second pass then divides by zero (Error where the book prints 4.23) |
| finance | 09 Real Estate | replace 48: 23 51 06; delete 49 | HP's listing (book page 32, PDF 36) has step 48 ST+6; Teenix's dump has RCL 6, + (one step longer), which adds the inflation term of the book's formula (page 30) but not the printed program's gross return 26.37 (it gives 58.67). The listing follows HP's printed program |
| finance | 10 Break Even Analysis | insert_after 47: 71 | HP's listing (book page 35, PDF 39) is cut off after step 47: its right-hand column holds only the note "*** M". Steps 44-47 repeat 31-34, which continue with step 35 ÷; Teenix's dump stops at 47 as printed. With 48 ÷ the program gives the book's M = 0.75 (without it, 20000000.00) |
| games | 04 Roulette | replace 54: 51 | HP's listing has step 54 + in the random-number routine (RCL7 pi + x^2 FRC); Teenix's dump has x, which keeps a zero seed at zero, so every spin shows 0.00 |
| games | 07 Black Jack | replace 39: 24 06 | HP's listing has step 39 RCL6 (the bet); Teenix's dump has RCL 5, so the bankroll moves by the player's total instead of the bet (65.00 printed, 68.00 shown) |
| mechanical | 07 Isentropic Flow | replace 53: 13 00 | HP's listing (book page 26, PDF 30) has step 53 GTO0 (the printer's slashed zero, read at 600 dpi); Teenix's dump has GTO 8 and the program has no label 8, so example 2 stops with Error where the book prints M = 2.11 |
| navigation | 10 Rhumb Line Nav | insert_after 86: 15 12 / 15 13 06 | HP's listing (book page 33, PDF 37) has 87 RTN and 88 *LBL6 after 86 RCL6; Teenix's dump lacks both (its GSB 6 at step 66 had no label), and the printed courses 274.79 and 10.73 need them |
| statistics | 08 Parabolic Curve Fit | replace 40: 23 41 09 | HP's listing (book page 25, PDF 29) has step 40 ST-9 (STO- 9, 23 41 09); Teenix's dump has STO 9 (23 09), and the printed a2, a1, a0 and y(4) need STO- 9 |

Games programs that end in a blinking result (Racetrack, Pinball, Submarine,
Artillery) are stopped with `stop:`, which holds R/S until the program stops,
after a wait that lets the program reach its endless blinking loop with
margin; a short timed press was missed or landed mid-computation. Where the book has
the user key a function into program memory (18 Newton's Method, 19 Numerical
Integration example 2), the script does exactly that: `switch:` moves the
PRGM/RUN slide, the book's keys are pressed in PRGM mode and the calculator
places the steps itself. `09 Moon Rocket Lander` has no worked example in the
book. Per-book records:
[`hp19c29c-verification/`](hp19c29c-verification/).

## Errata in HP's books

Errors in HP's own books found while checking them, as opposed to errors in
Teenix's transcriptions (above). In each case the program, the emulated
calculator and the book's own worked example agree with each other and
disagree with the one printed item.

| Book | Page | Printed | Correct | Evidence |
| --- | --- | --- | --- | --- |
| HP-25 Applications Programs 00025-90011 Rev. E, AP25 Newton's Method | listing, step 45 | code `15 73` beside the key `g ABS` | `15 03` | On the HP-25 `15 73` is g π (owner's handbook); `g ABS` is `15 03`, which Teenix's dump holds and the published example needs |
| HP-19C/HP-29C Solutions: Civil Engineering, 06 Mohr Circle for Stress | page 16 (PDF 20), example figure | s2 = -5524.77 | -5524.17 | The same figure's own values give s2 = (sx + sy)/2 - smax = 10000 - 15524.17 = -5524.17; the tape on page 17 prints -5524.17, and so does the emulated 19C running the book's example |

## HP-25 Applications Programs: notes

Book: 00025-90011 Rev. E 7/76, https://literature.hpcalc.org/community/hp25-apps-en.pdf
(SHA-256 `37d7c168…513c`); Teenix cites Rev. C 8/75. Every printed listing and
example was read from the page images and compared with the listing; the
per-program record (pages, comparison, checks) is in
[`hp25-applications/verification/`](hp25-applications/verification/).

- **Teenix's text listings** agree with his dumps: 1,938 steps, 123 distinct
  mnemonics, each always the same keycodes.
- **Printed listings** end with a `GTO 00` step that is not in our listings:
  that is the cleared-memory filler, which CLEAR PRGM puts back.
- **AP25 Newton's Method, step 45:** the book prints code `15 73` beside the
  key `g ABS`. On the HP-25 `15 73` is g π (as in the owner's handbook) and
  `g ABS` is `15 03`, which is what Teenix's dump and our listing hold and what
  the published example needs. The book's code is a misprint.
- **Titles** follow the book where Teenix's differ (AP15 "Future Value", AP16
  "Internal Rate of Return", AP51 "a, A, C"); each such listing says so.
- **User-defined functions.** AP25 (Newton's method) and AP27 (differential
  equations) leave steps for the user's own f(x). Their scripts key the
  book's example function in as the book instructs: GTO to the step before,
  `switch: 1 0` (PRGM), the book's keys, `switch: 1 1` (RUN); the HP-25
  writes each key over the next step. So every listing here is a pure
  conversion of Teenix's dump.

How the scripts key the examples, where the printed keystrokes alone are not
enough (no printed value is ever changed):
- `f PRGM`, `f REG`, `f FIX` have no key legends of their own: they are keyed
  as `f #32`, `f #33`, `f #11` (keycodes).
- Where the book prints a result with more or fewer digits than FIX 2, the
  script sets FIX first (AP23, AP26-AP28, AP45, AP47); AP06's fraction and
  AP25's last f(x) are checked in the digits the display shows, which round to
  the printed value.
- Where the book says to ignore a sign (AP45, AP47 areas), the script keys
  `g ABS` before comparing; AP13 and AP14 multiply the program's periodic rate
  to the annual percentage the book prints; AP17 adds the book's 2 days.
- Inputs that the book gives in a figure (AP46, AP47 courses and corners) are
  read from the figure; AP07, which runs until the user stops it, is stopped
  after 300 s (its result settles after 100-150 s).
- `wait:` lines let a program finish before the next key: a key pressed while
  the HP-25 is running stops it.

`=> value` passes only when the display shows the value unchanged for 1.5
emulated seconds (within 30 s), so a value shown during a PAUSE or while the
program is still running does not match.
