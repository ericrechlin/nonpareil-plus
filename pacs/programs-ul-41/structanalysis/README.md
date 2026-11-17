# HP-41 Users' Library Solutions: Structural Analysis

- Manual: `pacs/manuals-ul-41/hp41-ul-structanalysis-en.pdf`
- SHA-256: `df4f4b67e061367feebf6730675a39c629e3f65cc3be46570354f7288e37f7ef`
- Title: HP-41 Users' Library Solutions: Structural Analysis. Part number as printed on the back cover:
  00041-90384 (no date printed).
- Book page n is PDF page n + 4.
- The listings and the example tapes are printed with the European convention (comma as the decimal
  point, period as thousands separator); the scripts use the emulator's display and printer format.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Beam Calculation | 2-13 | 340 | 091 | script (examples 1 and 2) | ok; 41CX (634 bytes) |
| 02a | Continuous Beam | 14-28 (listing 24-26) | 235 | 025 | script (example 1 case 1, example 3 case 1) | ok; 41CX |
| 02b | Continuous Beam, extended program | 22, 26-27 | 309 | 025 | script (example 5, extended program) | ok; 41CX |
| 03 | Maximum Maximorum Bending Moment | 29-40 | 255 | 16+n (script 030) | script (examples 1 and 2) | ROM-listing check: tool limit (15-character text step 245) |
| 04 | N-Truss Girder | 41-56 | 346 | 017 | script (example 1, with printout) | ok; 41CX |
| 05 | Characteristics of Composite Cross-Sections | 57-66 | 230 | 014 | script (example 1, with printout) | ok; 41CX |

All programs have a worked example, so none is formula-settled. The scripts for 01, 03, 04 and 05 load the printer
module (`82143a.mod`), which the programs' printer steps (ACA, ACX, PRBUF, PRA, ADV) need.

## Programs in the contents

The book's five contents items are the five programs; the Continuous Beam item holds two listings: the program as
printed on pages 24-26 (steps 1-235, ending `.END.`) and the extended program of pages 26-27 (same steps 1-234, step
235 `RTN`, steps 236-309 added, ending `END`). They are 02a and 02b.

## Transcription notes

- The book's listings and tapes are in double width, so text steps longer than 8 characters wrap on the tape (8
  characters of the step on the first row, the rest right-aligned on the second). The wrapped texts of 01 (`BEAM`), 03
  (step 245) and 04 (steps 29, 34, 38, 47, 63, 115, 128, 131, 134, 135, 295, 296) were joined from the two rows; the
  number of spaces was settled by measuring the printed pitch and from the example printouts (for example
  `"MOMENT    SHEAR"` has four spaces, the tape shows `MOMENT    SHEAR`).
- 01 step 328 `"   Q"` (three spaces before Q) is settled by measuring the print; it is not checked by any example.
- 03 step 134 `"⊢  M="` (two spaces) and step 251 `"⊢    "` (four spaces after the append mark) were settled by measuring.
- 02a/02b step 226 `"⊢? "` has a trailing space (the tape shows `F.N? =1.00`); 03 step 227 `"⊢?"` has none
  (`L?=12.00`).
- `E2` and `E4` (03 steps 31, 40, 179, 190, 199) are printed with no mantissa digit and are written ` E2` / ` E4`.
- No text in this book contains parentheses, so the 82143A's angle-bracket glyph for ( and ) does not occur.

## Script notes

- The displays of the book are in European format; the comparisons use the emulator's `1,674.92` style. The
  thousands comma prints as `#` on the emulated printer (05 script).
- `=>` checks on a `wait:` line are not evaluated; the scripts put the final display check on the next `keys:`
  line.
- 02a/02b: where the tape shows no `UL?` line the user pressed the next label at the `UL?` prompt; the scripts do
  the same. The book keys a key assigned to `CB` as `A` (new case): the scripts use `XEQ CB`.
- 03: no data card reader is used (`D?` is continued with R/S, as the book allows); the printed output of the
  extended mode (flag 01) is not run.
- 04: the first tape line of example 1 shows `Y ? 4.50 X ? 15.35` twice (the user retyped Y and X); the script's
  printout has it once. `A =` and `B =` are printed in double width, which the emulated printer shows as graphics.

## Known differences

None: every worked example reproduces the book's values (MB, MAX.M, MM, SX, SM ... as printed).

## Printed errors

None found.

## Check status (`ul_41.py check structanalysis`)

Raw files current; all scripts pass. One failure comes from the check tool, not from the listing:

- `hp41_raw_check.py` and the 15-character text `"MOMENT    SHEAR"` (03 step 245): the ROM lists it over two lines
  (`?MOMENT` then the rest) and the line is reported as a mismatch (the same tool limit as geometry 08's 14-character
  text). All other 254 lines of 03 match.
