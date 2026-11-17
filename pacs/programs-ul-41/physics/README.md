# HP-41 Users' Library Solutions: Physics

- Manual: `pacs/manuals-ul-41/hp41-ul-physics-en.pdf`
- SHA-256: `b48b498f40a5680d816e88925e6af9cf650c6d69671bcf2e4e9eab603f2b0eb3`
- Title: HP-41 Users' Library Solutions: Physics. Part number and date as printed on the back cover:
  00041-90142 Rev. C 5/83.
- Book page n is PDF page n + 4 (the contents page is PDF page 4).

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Black Body Thermal Radiation | 1-9 | 170 | 009 | script (lamp filament) | ok (display clipped, below); 41cx script |
| 02 | Black Hole Characteristics | 10-14 | 81 | 004 | script | ok (display clipped, below) |
| 03 | Special Relativity Conversions | 15-22 | 167 | 005 | script (examples 1, 2) | ok |
| 04 | Three Dimensional Special Relativity | 23-31 | 203 | 016 | script | ok; 41cx script |
| 05 | Einstein's Twin Paradox | 32-37 | 56 | 003 | script | ok |
| 06 | Delta-V Orbit Simulator | 38-49 | 294 | 011 | script | ok (display differences, below); 41cx script |
| 07 | Equations of Motion | 50-58 | 228 | 005 | script | ok; 41cx script |
| 08 | Isotope Overlap Corrections | 59-66 | 133 | 011 | script (3 samples) | ok; needs the printer module (ADV) |
| 09 | Semi-Empirical Nuclear Mass Formula | 67-75 | 209 | 025 | script (titanium) | ok; 41cx script |
| 10 | Clebsch-Gordan Coefficients and 3J Symbols | 76-84 | 222 | 018 | script | ok; 41cx script |
| 11 | 32-P Remaining on Day of Year | 85-90 | 195 | 013 | script (examples 1, 2) | ok; 41cx script |

All eleven programs have a worked example, so none is formula-settled. `ul_41.py check physics` is clean:
raw files current, ROM listing agrees with every listing, keyed compile agrees, all scripts pass.
Programs 01, 04, 06, 07, 09, 10 and 11 are over the 41CV's import size and their scripts use `model: 41cx`
(the book marks 04, 06 and 09 "requires one additional memory module").

## Known differences

None in the programs. Every example result agrees with the book to the digits the book prints.

## Display differences between the book's examples and the scripts (not program differences)

The scripts expect what the 12-cell display shows; the book's displays are clipped or formatted by hand:

- 01: the book prints `EbTOT=188.094`; the display shows `bTOT=188.0938`.
- 02: `MASS=`, `TEMP=`, `RAD=`, `LIFE=` show as their last 12 cells (`ASS=1.9900E33` ...); `RAD` shows `D=295,512.3832` with the commas the 41 prints.
- 03: after `.511 B` the book prints `.5110`; the 41 shows `0.5110`.
- 06: the angle sign shows as `?`; digits are grouped with commas; the first `R=` shows `R=7,100,000.000` (the book prints `R=7100000.00`, clipped).
- 08: after FIX 0 the display keeps the decimal point and the text's trailing space: `TX= 1,010.`, `NEXT= 2.` (book `TX=1,010.`, `NEXT=2`).
- 10: the book prints `2.9277 E-1`; the display shows `2.9277E-1`.
- 11: the book prints `CPM=1.148E4`; SCI 4 gives `1.1484E4` (0.3 x 3.8280E4).

## Printed forms (listings kept as printed)

- The angle sign printed on the tape in 06 (`"⊢∡ ?"`, `"∡P="`, ...) is the 82143A character 0x0D, written `\x0D`.
- The tape prints the 41 characters ( and ) as angle-bracket-like glyphs; none occurs in this book's listings.
- Local label `00` is used several times in one program (05 steps 19, 29, 40; 06 steps 90, 119, 179, 275, 289
  07 steps 50, 63, 78, 107, 161). As printed; GTO finds the next one forward and the examples run.
- 11 step 76 is `%` (the tape glyph read at 250 dpi); steps 77 and 78 are both `-`.
- 01 steps 17 and 27 print `5.6693 E-12` and `.171312 E-08` with the wrapped exponent; written as printed.
- 04 step 07 is `FS? 00` (not `FS?C`), as printed.
- 03 step 134, 04 step 146, 08 step 103 (`ADV`): `SF IND 00`, `GTO IND 12`, `ADV` as printed.
