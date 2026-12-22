# HP-19C printed tapes: Finance (00029-90007)

Book: `hp19c29c-sol-finance.pdf`. Scripts: `pacs/programs-teenix/hp19c29c-finance/19c/`.
Tape lines transcribed from HP's page images; folder rerun afterwards.

Every *** line on these tapes comes from a PRTx press: no 19C listing in this folder contains PRTx
except 01 Direct Reduction 19C. All tapes are NORM.

| Program | Book page / PDF page | Tape mode | `print:` checks |
|---|---|---|---|
| 01 Direct Reduction 19C | 2 / 6 | NORM (program prints) | 37 |
| 01 Direct Reduction 29C | 2 / 6 | none | 0: the book's tape is of the 19C version of the program, not the 29C version run on the 19C |
| 02 Internal Rate of Return | 5 / 9 | NORM | 10 (tape line 1 `GSB1` not checked, see below) |
| 03 Straight Line | 9 / 13, then 21 / 25 (crossover part 3) | NORM | 35 (25 + 10) |
| 04 Sum Of Years | 13 / 17 | NORM | 25 |
| 05 Variable Rate | 17 / 21, then 21 / 25 (crossover part 2) | NORM | 39 (31 + 8) |
| 06 Crossover Point | 21 / 25 | NORM | 5 |
| 07 Rate Conversion | 24 / 28 | NORM | 4 |
| 08 Lease Vs Purchase | 27 / 31 | NORM | 9 |
| 09 Real Estate | 30 / 34 | NORM | 13 |
| 10 Break Even Analysis | 33 / 37 | NORM | 16 |

No value discrepancies: every printed value and key that is checked matches HP's tape.

## Tape lines left unchecked in the first pass, and why

- Leading tape lines in 02-10: each script keyed `f GSB 2` (FIX 2, which the tapes do not show) on
  the same `keys:` line as the first inputs; in NORM that prints `FIX2`, which is on no tape, and the
  rules allowed additions only. So `switch: 2 2` came after that line and these lines were not checked:
  - 02: `GSB1` (also the 4.00 the script reads from the display; the tape does not print it)
  - 03, 04: `40.25 ENT↑`, `30000.00 ENT↑`, `375000.00 ENT↑`, `1.00 GSB1`
  - 05: `40.00 ENT↑`, `30000.00 ENT↑`, `375000.00 ENT↑`, `1.50 GSB1`
  - 06: `1.50 ENT↑`, `40.00 ENT↑`, `30000.00 ENT↑`, `375000.00 GSB1`
  - 07: `100.00 STO0`, `12.00 STO1`, `21.00 STO3`, `GSB1`
  - 08: `14972.00 STO1` through `84.00 GSB1` (6 lines)
  - 09: `30000.00 STO1`, `23500.00 -`
  - 10: `0.40 ENT↑`, `0.50 ENT↑`, `1000000.00 GSB1`

  In 07-10 the stop that ends that first line is printed with PRTx pressed in MAN mode (MAN prints
  the same `v ***` line), and NORM is set right after it.
- 03, page 9: the tape ends with an extra `R/S` the script never presses; not checked.
- 05, crossover part 2 (page 21 / PDF 25): the book's tape starts at `18.00 GSB2`; the book keys
  program 5 right after program 6 and does not show the inputs being entered. The script enters them
  again, so `switch: 2 0` (MAN) is set around that line. The tape's last line (RES18) is printed too
  faintly to read (`.96528.99 ***`); its PRTx is pressed but the line has no `print:` check. The
  script's display check expects 186528.99.

Symbols: the emulator's characters for the same keys: `ENT↑`, `×` (the book's `x` on page 5),
`ST+1`, `-`.

## PASS count (stdout `^PASS line`)

136 before, 292 after (+156). No FAIL lines. `tools/teenix_19c_scripts.py --check` passes.

## Consolidation pass

The FIX 2 (and in 02 the CLEAR REG, which the tape doesn't show) now has its own keys line in both the 29C and 19C
scripts, with unchanged keys, so NORM starts right after it and the leading tape lines listed above are checked:
02 `GSB1`; 03-10 every listed line (32 lines in all). Each matched the emulator; 08's six lines were read off page 27
again. Still unchecked: 03's trailing `R/S` and 05's faint RES18 line.
Folder: 324 checks (stdout `^PASS line`), no FAIL lines.
