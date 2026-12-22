# HP-19C printed tapes: Electrical Engineering (00029-90008)

Scripts: `pacs/programs-teenix/hp19c29c-electrical/19c/`. Tape lines transcribed from the PDF's
400 dpi page images; folder rerun afterwards.

| Program | Book page / PDF page | Tape mode | `print:` checks (first pass) |
|---|---|---|---|
| 01 Resistive Reactive Circuit | 2 / 6 | NORM; starts after `f SST 4` (ENG 4), which the tape does not show | 22 (see the note on 942.48) |
| 02 Impedance Ladder Network | 5 / 9 | NORM; the tape starts with FIX2 | 19 |
| 03 T Attenuator | 8 / 12 | NORM | none: tape starts in FIX 4, see below |
| 03 PI Attenuator | 11 / 15 | NORM | none: same |
| 04 Wye Delta | 14 / 18 | NORM; starts after `f GSB 2` (FIX 2), not on the tape; the GSB 1 / GSB 2 flag outputs are not printed, so no PRTx after them | 10 |
| 05 PI Network Impedance | 17 / 21 | NORM | none: same |
| 06 Active Filter Design | 21 / 25 | NORM; the tape starts with FIX2 | 23 |
| 07 Butterworth Filter Design | 24 / 28 | NORM | none: same |
| 08 Standard Resistors | 27 / 31 | NORM; the tape starts with ENG4 | 22 |
| 09 Smith Chart Conversions | 31 / 35 | NORM; starts after `f GSB 2` (FIX 2), not on the tape | 18 |

Every `***` line on these tapes is a PRTx press after a program stop; no tape shows traced
program steps. Symbols: the emulator's `ENT↑`, `X⇄Y`, `√X` for the book's glyphs of those keys.

## Four tapes start in a display format the script never set

In 03 T, 03 PI, 05 and 07 the tape's first entries print with 4 decimals (`75.0000 ENT↑`,
`50.0000 GSB1`; 05 `500.0000 ENT↑`, `50.0000 ENT↑`, `10.0000 GSB1`; 07 `6.0000 ENT↑`,
`50.0000 ENT↑`); the scripts started in the power-on FIX 2 and the emulator printed `75.00 ENT↑` and
so on. No format key is on these tapes: the book's calculator was left in a 4-decimal format. After
those lines, once the program sets ENG 4, every remaining tape line in all four matched the emulator
exactly in a trial run (probe lines, since removed).

## Reading notes (faded thermal print)

The 19C prints a slashed zero; on faint tapes a 0 or 8 that has lost dots can look like a 6, 5 or P
(`10.-06` looks like `10.-66` on page 21, `500.0000` like `500.0006` on page 17).

- 01, page 2 (PDF 6), line 9, `942.48+00 ***`: the second decimal digit is faint. At 400 dpi there
  is one dot in the upper-right column above the middle bar, where an 8 has ink and a 6 has none;
  read as 8, which agrees with the script's display check `942.48 00`.
- 01, line 17, `80.000+00`: the leading 8 is faint but its upper-left dot is present.
- 08 (p. 27 / PDF 31): exponents that look like `+02`, `+30`, `+05` are read as `+00`, `+00`,
  `+06`: ENG exponents are multiples of 3 and the mantissas (430.00, 470.00, 3.3000, 3.6000) are clear.
- 02: the last angle is `0.98` with a slashed zero, as in the 29C verification report.

## PASS counts (stdout `^PASS line`)

66 before, 180 after (+114 = 22 + 19 + 10 + 23 + 22 + 18). No FAIL lines.
`tools/teenix_19c_scripts.py --check` passes.

## Consolidation pass

03 T, 03 PI, 05 and 07: both scripts now key FIX 4 first, the format the tapes start in (left from earlier use; no
format key is on the tape). The 29C checks all pass as before; the 19C checks the four whole tapes (55 lines), each
compared with its page (03 PI's `6.0000 GSB2` read at 400 dpi). Every tape in this book is
now checked. Folder: 235 checks, no FAIL lines.
