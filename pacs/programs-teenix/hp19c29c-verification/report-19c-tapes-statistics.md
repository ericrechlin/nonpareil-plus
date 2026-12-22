# HP-19C printed tapes: Statistics (00029-90006)

Book PDF: `hp19c29c-sol-stat.pdf`. Scripts: `pacs/programs-teenix/hp19c29c-statistics/19c/`.
Tape lines transcribed from HP's page images; folder rerun and tapes spot-checked
against the page images (09 Paired T Statistic, page 26: all 19 lines).

Every tape in this book is NORM mode with FIX 2 set before it (FIX 2 is not on the tape), so each
script gets `switch: 2 2` right after `keys: f GSB 2`, and each `value ***` line is a `keys: PRTx`
added after the matching stop. All `print:` values were read from the page images.

| Program | Book page / PDF page | Tape mode | `print:` checks |
|---|---|---|---|
| 01 Arithmetic | 1 / 5 | NORM | 16 |
| 02 Basic Statistics | 4 / 8 | NORM | 35 (the model script) |
| 03 Analysis of Variance | 8 / 12 | NORM | 28 |
| 04 Chi Square Dist | 11-12 / 15-16 (two tapes) | NORM | 15 |
| 05 T Distribution | 14 / 18 | NORM | 6 |
| 06 F Distribution | 17 / 21 (two tapes) | NORM | 8 |
| 07 Poisson Distribution | 20 / 24 | NORM | 5 |
| 08 Parabolic Curve Fit | 23 / 27 | NORM (printer set to MAN around the script's RCL checks, which are not on the tape) | 23 |
| 09 Paired T Statistic | 26 / 30 | NORM | 19 |
| 10 T Statistic 2 Means | 29 / 33 | NORM | 24 |
| 11 Chi Square Eval | 32-33 / 36-37 (two tapes) | NORM | 31 (last tape line not checked, see below) |
| 12 2 x K Contingency | 35 / 39 | NORM | 17 |

## Discrepancies

None. Every legible tape line matches the emulator's printout: keys, entries and values.

## Notes

- **11 Chi Square Eval, page 33 (PDF 37), example 2**: the last tape line (E, after `R/S`) is
  smudged on the page. It reads as `2?.?? ***`, with only the leading 2 legible. That line and its
  PRTx are not checked. The `R/S` line before it is checked. The script's display check `=> 20.00`
  is unchanged.
- **08 Parabolic Curve Fit**: the script checks the eight sums with RCL keys before `GSB 2`. Those
  keys are not on the tape, so the script adds `switch: 2 0` (MAN) before them and `switch: 2 2`
  (NORM) after them. The tape is checked in full.
- Entries print as keyed: `9.591 GSB1` (page 11) and `2.201 ENT↑` (page 14) appear on both the tape
  and the emulator's printout, even though the display is in FIX 2.
- Glyphs: the book's `ENT↑`, `Σ+`, `CLΣ` (f CLx, page 26) and `CLRG` (f EEX = CLEAR REG) match the
  emulator's characters. No spelling substitutions were needed.

## Totals

`np-program-loader-test` on the folder (stdout `^PASS line`): 99 before, 291 after (+192 `print:`
checks). No FAIL lines. `tools/teenix_19c_scripts.py --check` passes.
