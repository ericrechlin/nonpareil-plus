# HP-19C printed tapes: Mathematics (00029-90005)

Book PDF: `hp19c29c-sol-math.pdf`. Scripts: `pacs/programs-teenix/hp19c29c-math/19c/`.

The book's examples are printed as 19C tapes in NORM mode. Each script with tape checks sets `switch: 2 2` right after
its display-format key (`f GSB 2` FIX 2, `f GSB 0` FIX 0 or `f GSB 8` FIX 8, which no tape shows), adds `keys: PRTx`
after every stop whose result the tape shows as `value ***`, and checks the whole tape with `print:`. Values and keys
were read from the 400 ppi page images, not from the emulator.

| Program | Book page / PDF page | Tape mode | `print:` checks |
|---|---|---|---|
| 01 Cubic Equation | 1 / 5 | NORM, results via PRTx (tape starts with CLRG) | 27 |
| 02 Synthetic Division | 4 / 8 | NORM, results via PRTx | 24 |
| 03 Inv Hyperbolic Functions | 7 / 11 | NORM | 0: tape partly illegible (see below) |
| 04 Polynomial Evaluation | 10 / 14 | NORM, results via PRTx (no result printed after `2.00 GSB3`, so no PRTx there) | 27 |
| 05 Roots of Fx | - | - | 0: no 19C script in the folder |
| 06 3x3 Matrix Inversion | 16 / 20 | NORM, results via PRTx | 29 |
| 07 Base B Arithmetic | 19 / 23 | NORM, results via PRTx (FIX 0) | 19 |
| 08 Gaussian Quadrature | - | - | 0: no 19C script in the folder |
| 09 Gaussian Quadrature Fx | - | - | 0: no 19C script in the folder |
| 10 Bessel Function Jx | 28 / 32 | NORM, results via PRTx (FIX 8) | 12 |
| 11 Gamma Function | 31 / 35 | NORM, results via PRTx (FIX 8) | 8 |
| 12 Sin Cos Exp Integrals | 35 / 39 | NORM, results via PRTx | 13 |

Total: 159 `print:` checks, all passing.

## Discrepancies and unreadable tapes

No tape line that was added differs from the emulator's printout.

**03 Inv Hyperbolic Functions (page 7, PDF page 11): no tape checks added, tape partly illegible.** The tape is very
faint (two columns, examples 1-12). Two lines cannot be read with certainty even at the 400 ppi original:
- Example 3, the result line reads as `0.85 ***` (the last digit shows the segments of a 5; the lower-left segment
  of a 6 is missing or faded). The script and emulator give tanh(1.3) = 0.86.
- Example 6, the entry line reads as `-1.95 GSB3` (the last digit shows the segments of a 5), while the example
  says coth(-1.99) and the script keys `1.99 CHS GSB 3`.
Both look like a faded segment rather than a real difference (the following result, `-1.04`, is coth(-1.99)), but
the digits can't be confirmed from the page, so no `print:` lines were added rather than guessing. Most of the
rest of the tape (for example `1.50 GSB1`, `2.13 ***`, `5.90 GSB2`, `182.52 ***`, `-1.04 ***`, `5.40 GSB4`, `GSB7`)
is readable and matches the script's keys and display checks; the last result (`0.1?`, coth^-1(5.4), script 0.19)
is also too faint to confirm its last digit.

Notes:
- Symbol spelling: the book's X-exchange-Y glyph (01) is written as the emulator's `X⇄Y`. `CLRG`, `CHS`, `ST.0`
  (STO .0, in 12), `1.-04 STO0` and the 8-digit FIX 8 lines match the emulator as printed.
- 07, 11 and 12 tapes are faint; every character in them was identifiable at 400 ppi (for example 12's
  `0.46 ***`, `3.57 ***` and `0.80 ***`, 07's `4567. GSB3` and `61341563. ***`) and was checked.
- 06: the `R/S` between `0.35 ***` and `0.17 ***` is partly faded but readable as R/S.

## PASS counts (`np-program-loader-test`, folder `hp19c29c-math/19c`)

- Before: 63 `PASS line`
- After: 222 `PASS line` (63 + 159), no `FAIL line`, no `FAIL: ... script`.

## Consolidation pass

05 Roots of F(x), 08 Gaussian Quadrature and 09 Gaussian Quadrature for an Infinite Interval now have 19C scripts:
the hand-made `-example` listings are gone, and both examples of each are keyed as the book does (GTO 0/2, PRGM, the
book's f(x) keys, RUN), in the tape's order. Their tapes are checked in full (108 lines): NORM, with TRACE while f(x) is
keyed in PRGM mode, where the 19C prints each stored step (`66 STO0` ...), so the tapes also check the program steps the
book lists. Each was compared with its page. 03 stays unchecked (faint tape).
Folder: 340 checks, no FAIL lines.
