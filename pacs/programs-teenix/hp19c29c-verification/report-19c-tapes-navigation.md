# HP-19C printed tapes: Navigation (00029-90011)

Book PDF `hp19c29c-sol-navigation.pdf`, scripts in `pacs/programs-teenix/hp19c29c-navigation/19c/`.
Tape lines transcribed from HP's page images; folder rerun afterwards.

Every tape in this book is NORM mode: keys and their entries print, and each `value ***` is a PRTx
press (`keys: PRTx` added after the stop). FIX 2 / FIX 4 (`f GSB 2` / `f GSB 4`) is not on any
tape, so `switch: 2 2` goes after it. Symbols: the book's ENT↑, X⇄Y and ÷ are written with the
emulator's characters; `STO .1` prints `ST.1` on both.

| Program | Book page / PDF page | Tape mode | `print:` checks (first pass) |
|---|---|---|---|
| 01 Distance Horizon | 2 / 6 | NORM | 17 |
| 02 Distance Horizon Angle | 6 / 10 | NORM | 16 |
| 03 Distance Object | 9 / 13 | NORM | 15 (plus a `wait: 1`, see below) |
| 04 Velocity Triangle | 12 / 16 | NORM | 10 (plus a `wait: 1`, see below) |
| 05 Course To Steer | 15 / 19 | NORM | 15 |
| 06 Estimated Arrival | 18 / 22 | NORM | none: see below |
| 07 Great Circle Nav | 21 / 25 | NORM | 14 (tape faint, every digit legible at 300 dpi) |
| 08 Great Circle Comp | 24 / 28 | NORM | 8 |
| 09 Composite Sailing | 27 / 31 | NORM | 8 |
| 10 Rhumb Line Nav | 31 / 35 | NORM | none: see below |
| 11 Rhumb Reckoning | 35 / 39 | NORM | none: see below |
| 12 Celestial Navigation | 38-39 / 42-43 | NORM | 53 |
| 13 Sight Reduction Table | 42-43 / 46-47 | NORM | none: see below |

Total: 156 `print:` checks in 9 scripts. No printed value differs from the book anywhere.

## Programs left without tape checks in the first pass

All four are about the format of a keyed entry or a key the script does not press; in each case the
emulator printed every other tape line exactly as the book shows it (trial `print:` lines, removed).

- 06 Estimated Arrival, page 18 (PDF 22), example 1, tape line 5: the book has `2.0030 GSB1`; the
  emulator prints `2.003 GSB1`. The script keys `2.003` in FIX 2; the book's user keyed `2.0030`.
  The other 10 lines match.
- 10 Rhumb Line Nav, page 31 (PDF 35), example 2: the tape starts with a lone `+` key line (clear at
  400 dpi) before `-2.1342 ENT↑`; the script presses no `+`. All 14 other lines of examples 1-2 match.
- 11 Rhumb Reckoning, page 35 (PDF 39), tape line 2: the book has `120.5200 GSB1`; the emulator
  prints `120.52 GSB1`: the book's calculator was already in FIX 4 (left from an earlier run), the
  script's in the power-on FIX 2. The other 29 lines match.
- 13 Sight Reduction Table, pages 42-43 (PDF 46-47): example 1 ends in the program's FIX 1
  (`183.5 ***`), but examples 2 and 3 start with entries printed in FIX 4 (`33.3000 ENT↑`;
  `44.3400 ENT↑`, `26.0000 ENT↑`, `158.0000 GSB1`) where the emulator prints `33.30 ENT↑`,
  `44.34 ENT↑`, `26.0 ENT↑`, `158.0 GSB1`. A FIX 4 keyed between examples would print on a NORM
  tape, and none appears. The other 20 lines match, including `123.17 →H`, `+`, `203.4 -`, `→HMS`.

## Timing waits added (not tape fitting)

- 03 Distance Object, example 2: after `3 GSB 2` and `wait: 4` the slower 19C was still running. The
  script's first `R↓` halted the program instead (display 0.26, no `R↓` printed), and the second `R↓`
  then showed 0.75 only by coincidence: the old 19C script passed with an interrupted program. The
  tape has `R↓`, `R↓`, `0.75 ***`. With `wait: 1` added both R↓ execute (0.78, then 0.75) and print.
- 04 Velocity Triangle: with NORM printing, `GSB 1` was still running after `wait: 3` and swallowed
  the `9` of `90` (the tape would show `0.00 ENT↑`). `wait: 1` added (0.3 s already suffices).

## PASS count (stdout `^PASS line`)

71 before, 227 after (+156). No FAIL lines. `tools/teenix_19c_scripts.py --check` passes.

## Consolidation pass

The four programs without tape checks now follow what their tapes show the user keyed, in both scripts (the 29C
checks all still pass): 06 keys the entry `2.0030` (page 18); 10 presses the lone `+` that starts example 2 (page 31);
11 keys FIX 4 first (page 35); 13 keys FIX 4 before examples 2 and 3, in MAN on the 19C, since their entries print in
FIX 4 after the program's FIX 1 output and no format key is on the tape (pages 42-43). All four tapes are checked in
full (80 lines), each compared with its page. 03 also checks its first R-down (0.78) on
both models: the 29C script was sound (its R-down executes), and the check stops a halted program passing again.
Folder: 308 checks, no FAIL lines.
