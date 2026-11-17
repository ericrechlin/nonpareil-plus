# HP-41 Users' Library Solutions: Applied Statistics II

- Manual: `pacs/manuals-ul-41/hp41-ul-appliedstat2-en.pdf`
- SHA-256: `af91a074798e2145c0df343418133239d1e35c31e6c1b7d185c778f9ecf4cc81`
- Title: HP-41C Users' Library Solutions: Applied Statistics II (the contents page reads "Volume II", programs STAT.10 to
  STAT.18). Part number as printed on the back cover (PDF page 80): 00041-90292, Printed in U.S.A.; no date is printed.
  The back cover lists the programs under the title "Applied Statistics I".
- Book page n is PDF page n + 4 (the contents page is unnumbered). PDF pages 81-111 are the bar-code sheets, 112 the cover.
- STAT.16 is blank in the contents and has no pages.
- The book is a translation of a French/German/Italian original: the tape prints a decimal comma (`,05`, `2,3777`,
  `35,050`); the listings write a decimal point (same bytes).

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 10 | Two-Way ANOVA | 1-8 (listing 6-7) | 407 + END | 030 | script (examples 1 and 2, models I, II, mixed) | ok; keyed check: one tool limit |
| 11 | Three-Factor ANOVA | 9-15 (listing 13-14) | 362 + END | 050 | script (example 1) | ok; keyed check: tool limit |
| 12 | Three, Four and Five Factors at Two Levels | 16-23 (listing 21-22) | 367, no END printed | 080 | script (examples 1 and 2) | ok |
| 13 | Correlation Coefficient | 24-32 (listing 30-31) | 397 + END | 026 | script (example 1, ungrouped data) | ok; example 2 not keyed |
| 14 | Linear Regression | 33-43 (listing 41-42) | 471 + END | 030 | script (examples 1 and 2) | ok |
| 15 | Analysis of Covariance | 44-50 (listing 48-49) | 431 + END | 055 | script (example 1) | ok |
| 17 | Non Parametric Rank Tests | 51-62 (listing 60-61) | 418 + END | 030 | script (example 1, Mann-Whitney, small and large) | ok; examples 2-4 not keyed |
| 18 | Non Parametric Frequency Tests | 63-72 (listing 70-71) | 441 + END | 040 | script (examples 1 and 2) | ok; example 3 not keyed |

All eight programs have worked examples, none is formula-settled. Every value checked in the scripts is the book's own
(for example F, P, S.C. and C.M. lines, `R.1.2=0.78`, `S.C.=55.61`, `L.S.=79.81`, `P.BIL=9.27E-4`, `G=1.685`).

## How the listings were made

The scan's listing pages are legible but blurred, so the printed listing was read against the book's bar codes (PDF pages
83-111), which encode the program bytes. The bar-code rows were decoded from the 400 dpi images and disassembled; every
listing page was then read line by line against that disassembly. The compiled RAW of each listing equals the bar-code
bytes (apart from the END), except for the two lines under Printed oddities.

## Modules and model

- The programs come from HP-67 cards: they use the card reader's HP-67 functions `7ISZ` (XROM 30,29) and `7DSZ` (XROM 30,23);
  the scripts plug `CARD-RDR.MOD`.
- All scripts use `model: 41cx`: the programs (624-839 bytes) are longer than the emulated 41cv can import (about 320 bytes,
  a tool limit; `ul_41.py check` takes the model from the script).
- The ANOVA programs run for many seconds (12 for about 100 s of emulated time): the script uses `wait:` before the final
  `=>`; after each program run the scripts check with an empty `keys:` line.
- `Σ` shows as `?` in the display: scripts expect `?=131.60`, `?B=12.83`, `?Y.=115.00`.

## Printed oddities (listings as printed)

- 10 prints `LBL "ANVA6"` where the instructions say `XEQ "ANVA.6"`; the listing is as printed (the script keys ANVA6).
- 10 step 281: `"D.L"` followed by a bullet (byte 00), written `\x00`.
- 12 prints no END (the page ends at RTN, step 367); the compiler adds it. The bar code has a further step `XEQ "ANVA8"`.
- 13 ends with `END`, the others with `.END.`.
- 14 steps 454 and 459 print `"L.I."` and `"L.S."` (final point); the bar code has `"L.I"` and `"L.S"`. Listing as printed.
- 14 step 202 prints `"D.L,"` (comma), as in the bar code.
- 11 step 240 `35,050` (written 35.050). 14 step 464 `2,3777`.
- 14 step 02 is the lower-case local label `LBL a`.

## Known differences

None: every example value that was keyed agrees with the book (the book's model I tables print S.C. with 3 decimals, the
calculator does the same).

## Check status (`ul_41.py check appliedstat2`)

Raw files current, ROM listings agree line for line (41cx), all eight scripts pass. The check reports only the keyed
compile for 10 and 11: the label `ANVA6`/`ANVA7` contains a digit, which the ALPHA keyboard keys as a letter, so the keyed
program differs from the line `ΣREG 14` / `CLΣ` onward (tool limit; the bytes equal the bar code).
