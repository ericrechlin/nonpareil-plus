# HP-41C Standard Applications Handbook

- Manual: `pacs/manuals-hp41-pacs/hp41-standard-en.pdf` (66 PDF pages; Hewlett-Packard scan, 400 ppi pages)
- SHA-256: `5d6762ce5f4d6bcf00149ca35ac864de727aba30bbeb7bc10ae7eed649c5e10e`
- Title: HP-41C Standard Applications Handbook, August 1980. Part number as printed: 00041-90018 Rev. D 8/80.
- Book page n is PDF page n + 2. The programs are the user-code ROM of the Standard Applications Pac
  (`STANDARD.MOD`, which the Modules window already ships); this book is the reference listing of that ROM.
- Every `.txt` is read from the printed 82143A tape (dot-matrix) in the scan. The module was used only afterwards, as a cross-check
  (below); no step was taken from it.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | RPN Primer (module label CLSTK) | 8-13 | 112 (no END printed) | 001 | script (examples 1-3) | ok |
| 02 | Calendar Functions (CLNDR) | 14-17 | 202 (no END printed) | 010 | script (examples 1-3) | ok; 41CX model (375 bytes) |
| 03 | Word Guessing Game (WORDS) | 18-21 | 98 (no END printed) | 019 | script (HP-41C) | ok |
| 03b | SPEL, the development routine of the Programming Highlight | 19 | 7 (no END printed) | - | none (no example; not in the Pac) | listing readback only |
| 03c | DESPEL, the development routine of the Programming Highlight | 19 | 12 (no END printed) | - | none (no example; the Pac's DESPEL is steps 87-98 of 03) | listing readback only |
| 04 | Arithmetic Teacher (TEACH) | 22-26 | 163 (no END printed) | 010 | script (subtraction example) | ok; 41CX model (358 bytes) |
| 05 | Hexadecimal-Decimal Conversion (HEX) | 28-30 | 142 (no END printed) | 021 | script (examples 1, 2) | ok |
| 06 | Financial Calculations (FIN) | 32-36 | 201 (no END printed) | 010 | script (examples 1, 2) | ok |
| 07 | Root Finder (ROOT) | 38-41 | 75 (ends with .END.) | 008 | script (examples 1, 2; the user functions R and WAVE are keyed in) | ok |
| 08 | Curve Fitting (LIN, EXP, LOG, POW) | 42-48 | 155 (no END printed) | 016 | script (examples 1-4) | ok |
| 09 | Vector Operations (CSUB, CADD, CDIV, CMULT) | 50-52 | 40 (ends with .END.) | 000 | script (examples 1, 2) | ok |
| 10a | Blackjack (CRD, DL, HT, S, SH ...) | 54-59 | 262 (no END printed) | 028 (see below) | script (the book's two hands) | ok; 41CX model (615 bytes) |
| 10b | Blackjack auto-play routine PL (Program Highlight) | 56 | 34 (ends with END) | - | none (the book gives no example for it) | listing readback only |

Programs with no printed END get the compiler's END. Programs 03b, 03c and 10b have no example in the book, no printed formula and no
values to check, so they have no script (the ROM reads each back as its listing; 03c's steps are also those of the module's DESPEL).
Each listing starts at 001, as printed (03, 03b and 03c are three separate printed listings).

## Checks

- `python3 tools/ul_41.py check standard`: clean (13 listings, 10 scripts). The real ROM lists each imported copy back as its listing,
  the keyed entry compiles the same bytes, and every script passes with the book's values.
- Cross-check against the module: `build/native-small/np-hp41-listing <kml> - <LABEL> <steps> STANDARD.MOD` lists each ROM program;
  every listing was aligned step by step with the ROM's text (display form of `hp41_raw_check.py`), and the full text of every quoted
  string (including trailing spaces and the append marker) was compared with the ROM's bytes. The module labels are in the table.
  Result: programs 01, 03, 07, 08, 09 and 10a are step for step identical to the module; 02, 04, 05 and 06 differ as listed below
  (the module is a later revision of those four, not a transcription error: the TEACH `*` and `/` routines were re-read on the page at
  400 ppi, and the other differences are whole extra entry labels that the book does not print). The long strings the display truncates (`"I HAVE BLACKJAC"`, `"YOUR BANK IS $"`) match in full.
- The same example scripts, with `module: STANDARD.MOD` in place of `raw:` (run once in the scratch area, not committed), pass
  against the ROM as well; for CLNDR, HEX and FIN the entry label is executed first (`XEQ CLNDR` also sets USER mode, `XEQ FIN` sets USER
  mode and FIX 2) so that the local labels A-E and a belong to the program in force.

## Book vs module

| Program | Book (printed listing) | Module (STANDARD.MOD ROM) |
|---------|------------------------|---------------------------|
| 02 Calendar | starts at `LBL A` (step 1); the note says to use CAT 1 to bring the pointer back | adds `LBL "CLNDR"`, `SF 27`, `RTN` in front of `LBL A` (3 steps), and a final `RTN` after `LBL 12 "DEC "` (206 steps shown against the book's 202) |
| 04 Arithmetic Teacher, `"*"` routine | steps 104-108: `*`, `STO 03`, `LASTX`, `/`, `LASTX` | `*`, `STO 03`, `RCL 05`, `LASTX` (one step fewer) |
| 04 Arithmetic Teacher, `"/"` routine | `LBL "/"`, `X<>Y`, `STO 03`, `*`, `STO 05` | `LBL "/"`, `X=0?`, `E^X`, `STO 02`, then the book's steps (a zero divisor becomes 1) |
| 04 Arithmetic Teacher, tune delay | subroutine `LBL "O"` (global, six `X<>Y`), called by `XEQ "O"` (6 calls in `"FF"`) | the same subroutine is the local `LBL 00`, called by `XEQ 00` |
| 05 Hexadecimal-Decimal | steps 1-105 (`LBL E` ... `RTN`) then `LBL A` | adds `LBL "HEX"` between the `RTN` and `LBL A` (143 steps) |
| 06 Financial | `LBL a` (clear) is the last routine | adds `LBL "FIN"`, `SF 27`, `FIX 2` in front of `LBL a` (204 steps) |

All other programs, including the Pac's own labels (`E^` for the book's `"E↑"`), are identical step for step.

## Printed inconsistencies and typography

- Blackjack: the User Instructions box on page 55 says SIZE 027; the status on page 59 and the highlight on page 56 say 028 (the
  program uses R00-R27). The listing and the script use 028.
- The book's display photographs are typeset and differ from what the calculator shows in spacing only: `7 B` is `7B` (05); `PMT, FV` is
  the program's text `"N, I, PV, PMT,F"` with `"⊢V"` appended (06, the ROM has the same string); `U = 5.00, V = 9.00` is `U=5.00,V=9.00`
  (09); `PMT=$-307.75`, `I=3.21%` and the Curve Fitting `R2=0.99` lines are as printed. The scripts check what the calculator shows.
- RPN Primer: the routine `E↑` cannot be named from the keyboard (no up-arrow key in ALPHA), so the script keys its two steps (`SF 05`,
  `ENTER`) by hand; the other routines are run by name instead of through the book's key assignments.
- Calendar prints no `RTN` after its last month name; the program ends there (END).

## Known differences

None: every worked example gives the book's value with the transcribed listing (and with the module).
