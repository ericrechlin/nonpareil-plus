# HP-19C printed tapes: Civil Engineering (00029-90012)

Book PDF: `hp19c29c-sol-civil.pdf`. Scripts: `pacs/programs-teenix/hp19c29c-civil/19c/`.

Every program's example is printed as a 19C tape in NORM mode. Each script now sets `switch: 2 2` right after
`keys: f GSB 2` (FIX 2, which no tape shows), adds `keys: PRTx` after every stop whose result the tape shows as
`value ***`, and checks the whole tape line by line with `print:`. All values and keys were read from the page
images (400 ppi originals for every tape), not from the emulator.

| Program | Book page / PDF page | Tape mode | `print:` checks |
|---|---|---|---|
| 01 Circular Sections | 1 / 5 | NORM, results via PRTx | 16 |
| 02 Rectangular Sections | 4 / 8 | NORM, results via PRTx | 12 |
| 03 Annular Sections | 7 / 11 | NORM, results via PRTx | 20 |
| 04 Pressure Vessels | 10 / 14 | NORM, results via PRTx | 12 |
| 05 Stress Thick Wall | 13 / 17 | NORM, results via PRTx | 23 |
| 06 MOHR Circle | 17 / 21 | NORM, results via PRTx | 12 |
| 07 Circular Plates | 20 / 24 | NORM, results via PRTx | 16 |
| 08 Circular Plates Fixed | 23 / 27 | NORM, results via PRTx (tape shows the book's FIX5 key) | 19 |
| 09 Compressive Buckling | 26 / 30 | NORM, results via PRTx | 12 |
| 10 Eccentrically Loaded Columns | 29 / 33 | NORM, results via PRTx (tape starts with RAD) | 15 |

Total: 157 `print:` checks, all passing.

## Discrepancies

None. Every tape line matched the emulator's printout, value and key.

Notes:
- Symbol spelling: the book's X-exchange-Y glyph (05) is written as the emulator's `X⇄Y`; `ENT↑`, `×`, `÷`, `1/X`
  and the exponent entry form `30.+06` match the emulator as printed.
- Where the tape shows no `***` after a key (05: `1.25 GSB1` etc.; 07/08: `15.00 GSB1`, `6.00 GSB2`), no PRTx was
  added; those script lines have no display check either.
- 06 MOHR Circle: the figure on page 16 labels s2 = -5524.77, but the tape (page 17) prints -5524.17, which is
  what the emulator computes and prints; the figure is a typo, the tape is correct.
- 03 Annular Sections: the last digit of `6.18 ***` is faint but readable as 8.

## PASS counts (`np-program-loader-test`, folder `hp19c29c-civil/19c`)

- Before: 49 `PASS line`
- After: 206 `PASS line` (49 + 157), no `FAIL line`, no `FAIL: ... script`.
