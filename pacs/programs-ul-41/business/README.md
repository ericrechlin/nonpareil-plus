# HP-41 Users' Library Solutions: Business Stat/Marketing/Sales

- Manual: `pacs/manuals-ul-41/hp41-ul-business-en.pdf`, SHA-256
  `92f47b818997131e51c834f5051ab7b3343be528cbb15a8fb1c3d2bcfab4a675` (100 PDF pages, a scan; the text layer is OCR).
- Title as printed: "HEWLETT-PACKARD HP-41 USERS' LIBRARY SOLUTIONS Business Stat/Marketing/Sales".
- Part number and date as printed (back cover): 00041-90094 Rev. D 4/81.
- Contents: 10 items, 12 programs (entry 4 holds three programs). Book pages are the printed page numbers.
  Quick-reference pages at the end of the PDF (PDF pages 78-99, magnetic-card layouts) are not programs.

| NN | Program | Book pages (PDF) | Steps | SIZE | Verified by | Status |
|----|---------|------------------|-------|------|-------------|--------|
| 01 | SMOOTH, Forecasting Using Exponential Smoothing | 1-7 (5-11) | 167 | 023 | worked example | ok |
| 02 | SV, Monthly Seasonal Variation Factors | 8-12 (12-16) | 82 | 014 | worked example | ok |
| 03 | MULT, Multiple Linear Regression | 13-19 (17-23) | 190 | 015 | worked example | ok |
| 04a | NORMAL, Normal and Inverse Normal | 20-25 (24-29) | 162 | 016 | worked example (A, B; no example for C) | ok |
| 04b | T, t Distribution | 20-29 (24-33) | 193 | 013 | worked example | ok |
| 04c | FDIST, F Distribution | 20-32 (24-36) | 101 | 008 | worked example | ok |
| 05 | STAT, Basic Statistics for Two Variables | 33-39 (37-43) | 140 | 017 | worked example | ok |
| 06 | AVG, Moving Average | 40-47 (44-51) | 150 | 6+ (006, then 015 in the example) | worked examples 1 and 2 | ok |
| 07 | GOMP, Gompertz Curve Trend Analysis | 48-52 (52-56) | 98 | 007 | worked example | ok |
| 08 | BEA, Break-Even Analysis | 53-58 (57-62) | 100 | 007 | worked examples 1 and 2 | ok, one known difference |
| 09 | LEARN, Experience (Learning) Curve | 59-63 (63-67) | 101 | 008 | worked example | ok |
| 10 | DEMAND, Price Elasticity of Demand | 64-68 (68-72) | 44 | 005 | worked example | ok |

Entry 4 of the contents (Normal, Inverse Normal, t and F Distributions) is three programs with three examples, so
its files are 04a, 04b and 04c.

## Notes on the listings

- The last step prints `.END.`; the ROM lists it as `END`, so the files say `END` with a comment.
- A lower-case local label (`LBL a`, `LBL b`) and lower-case text (`"a"`, `"b"`, `"c"`, `"Ed="`) are printed as such
  by the tape and are compiled as printed. `ul_41 check` upper-cases them (ROM-listing check) or can only key
  upper-case letters (keyed check), so those lines are `BYTES` lines with a comment giving the printed form
  (01 step 17; 03 steps 136, 139, 142, 181; 05 steps 8, 38; 07 steps 75, 77, 80; 10 step 22).
- Other lines that are `BYTES` for a checker limit, not for a synthetic step: text with a trailing space
  (02 step 9, 06 step 18); text with a digit (03 step 168, 04c steps 9 and 13, 09 step 8); numbers of ten digits
  (04a steps 8, 10, 12). The ROM listing and the keyed check skip `BYTES` lines, so those lines are checked only
  through the length and the neighbours; they were read twice from the page.
- 06 uses MOD (Extended Functions) and WDTA (card reader); the script names `EXT-FUNS.MOD` and `CARD-RDR.MOD`.
  The book names only the card reader.
- No program in the book uses a synthetic step.

## Printed errors

None found.

## Known differences

- 08 Break-Even Analysis, example 1: the book prints `UNITS=1920.00`; the calculator shows `UNITS=1,920.00`.
  The program does not touch flag 29 and the power-on state has the digit separator on; the book's calculator
  evidently had flag 29 clear. The script expects `UNITS=1,920.00`. The other values of the book (including
  commas elsewhere, for instance `N=10,000.00` in 09) agree.

## Display notes (not differences)

- The up-arrow and the Sigma in `D2↑=`, `Σe2=` (01) and `Z↑=` (03) show as `?` on the emulated display, and the
  scripts expect `?`.
- 01, 08: the book's FIX 2 is the stated status and is keyed in the script; the other programs set their own format.
- 06: the book's "[R/S] [R/S]" after each `MA3=` is two presses; the first shows a partial `MA6=` the book does not
  print (not checked). Example 2 continues in memory instead of reloading the data card.
- 01 and 03: the book's "[///]" in "[///] [B]" and "[///] [A]" is the gold shift key (printed as a box in the
  scan).
