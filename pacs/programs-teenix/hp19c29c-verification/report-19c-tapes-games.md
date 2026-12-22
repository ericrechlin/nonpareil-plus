# HP-19C printed tapes: Games (00029-90010)

Folder: `pacs/programs-teenix/hp19c29c-games/19c`. Tape lines transcribed from HP's page images;
folder rerun and 06 Bell Fruit's tape (page 20, all 25 lines) spot-checked against the
page image.

Every program's example in the book is printed as a 19C tape, all in NORM mode. NORM prints keys and
their entries; each `value ***` result is a PRTx press, added as `keys: PRTx` right after the stop
that shows it.

| Program | Book page / PDF page | Tape mode | `print:` checks |
|---|---|---|---|
| 01 Racetrack | 2 / 6 | NORM | 31 |
| 02 Pinball Machine | 6-7 / 10-11 | NORM | 82 |
| 03 Ball Rotation Pool | 10 / 14 | NORM | 34 (first 3 tape lines unchecked, see below) |
| 04 Roulette | 13 / 17 | NORM | 23 |
| 05 Tic Tac Toe | 17 / 21 | NORM | 45, the whole tape |
| 06 Bell Fruit | 20 / 24 | NORM | 29, the whole tape |
| 07 Black Jack | 23 / 27 | NORM | 36 |
| 08 Cannibals and Missionaries | 26 / 30 | NORM | 30 |
| 09 Hunt a Moving Submarine | 29 / 33 | NORM | 28 |
| 10 Artillery Game | 34 / 38 | NORM | 25 (solution (1) only; the script doesn't run solution (2)) |

## Tic Tac Toe and Bell Fruit: keys now follow the tape

In the first pass both had one tape line the scripts' keys could not produce:

- 05 Tic Tac Toe: the tape shows `0.154763657 STO7`. The script keyed R7 as the user instructions
  (page 18) give it, `1.5476365774 EEX CHS 1`, which prints `1.5476365-01 STO7`. The tape's entry is
  that constant keyed as a decimal and cut to the 10 digits the calculator takes.
- 06 Bell Fruit: the tape starts `32147.000 GSB5`, in FIX 3; the script started in FIX 2.

Both 29C and 19C scripts now key what the tape shows (`.154763657 STO 7`; FIX 3 first, on its own
line). The 29C scripts still pass all their checks, and the 19C tapes are checked in full.

## Notes

- Stopping a running program (`stop:`): Racetrack, Pinball, Submarine and Artillery stop a running
  program with `stop:`. Neither the tapes nor the emulator print an `R/S` for that press. Where the
  tape then shows the value, a PRTx follows (Racetrack 0.00, Submarine 1.00, Artillery 0.00000).
  Pinball's tape shows no value after any of its stops, so no PRTx there.
- Results the tape doesn't show get no PRTx: Racetrack GSB0 (5.00), Ball Rotation GSB1 (-1.00),
  Submarine GSB1 (1.00), Artillery GSB1 (10.00000).
- 03 Ball Rotation Pool: the script's first line `f GSB 2 11 STO 6 1.2345987 STO 7 GSB 1` holds the
  FIX 2 the tape doesn't show, so in the first pass NORM started after it and the tape's first three
  lines (`11.00 STO6`, `1.2345987 STO7`, `GSB1`) were not checked. The 9 "more play" shots the book
  doesn't print run in MAN (`switch: 2 0`); NORM is set again before "(after more play)".
- Symbols: the emulator's `ENT↑` and `R↓`; the book's slashed zeros (`ST02`, `RCL0`) are `STO2`, `RCL0`.
- No tape was illegible. Two marks in Tic Tac Toe (after `9.` in game 1 and after the last `***` in
  game 4) are print specks.

## PASS counts (stdout `^PASS line`)

158 before, 521 after (+363). No FAIL lines. `tools/teenix_19c_scripts.py --check` passes.

## Consolidation pass

03 Ball Rotation Pool: the FIX 2 now has its own keys line in both scripts (keys unchanged), so the tape's first
three lines (`11.00 STO6`, `1.2345987 STO7`, `GSB1`) are checked too. Folder: 524 checks, no FAIL lines.
