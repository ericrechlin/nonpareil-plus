# HP-41C Games Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-games-en.pdf`
- SHA-256: `635d53801f97ee3fdb076372e738e47c54b7ae225f2a9cbf48088bd3634534ed`
- Title as printed: HP-41C Games Pac
- Part number and date as printed: 00041-90125 Rev. B 7/80
- Module: `GAMES.MOD`, model 41cv (the printer example also plugs `82143a.mod`). Page numbers
  below are the manual's printed page numbers (PDF page = printed page + 4).

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Submarine Hunt | 9-14 | 1 (easy game) | `01 Submarine Hunt.script` | 8 of 8 pass; known difference |
| 02 | Space War | 15-27 | 1 (2 groups of 4 Alglogs) | `02 Space War.script` | 93 of 93 pass; known difference |
| 03 | Super Bagels | 28-31 | 2 | `03 Super Bagels.script` | 29 of 29 pass |
| 04 | Hangman | 32-33 | 1 | `04 Hangman.script` | 13 of 13 pass |
| 05 | Pinball | 34-39 | 1 (only the start can be scripted) | `05 Pinball.script` | 4 of 4 pass; flipper play not scripted, see below |
| 06 | Craps | 40-41 | 1 | `06 Craps.script` | 8 of 8 pass |
| 07 | Biorhythms | 42-47 | 3 | `07 Biorhythms.script` (examples 1, 2), `07 Biorhythms with printer.script` (example 3) | 24 of 24 pass; 13 of 13 pass |
| - | Appendix A | 49 | none | no worked example | - |

## Notes

- Seeded games are deterministic: running a script twice gives the same result, and Space War
  (seed .23), Super Bagels (seed -75192.23), Craps (seed -23) reproduce the manual's play.
- 01: after the manual's four sonar scans and `.5 ENTER 8.25 A` the manual prints BOOM, 1.CAN,
  4.SCANS, HARD? Y/N; the emulated game misses (MISSED, then ORDERS), and the check expects ORDERS (known difference, ../README.md). With seed 45.6 and no scans first the same drop does hit, so the
  game's random sequence depends on the scans and differs from the manual's run. The first
  draft's `keys: USER` was wrong (SUBHUNT switches USER mode on, pressing it turned it off and
  gave NONEXISTENT).
- 02: the manual prints `SHIELDS GONE` twice (page 24 and page 25); the ROM shows `SHEILDS GONE`
  (typo in the ROM). Both checks expect the shown text (known difference, ../README.md). SIZE 024
  is keyed first; the manual keys it after the SIZE>=24 prompt, which does not appear here.
  The earlier draft's shift of the log lines came from checking `0 DAYS OUT` one R/S too late.
- 05: after `E` shows FIRE, each ball's scoring lines (SPINNER 600, L FLIPPER ...) are shown for
  about a second and the flipper keys (1, 3, 2) must be pressed inside that second. The script
  runner presses a key only after the display has settled (and a line with no check waits for
  the program to stop), so the flipper presses cannot be timed; the rest of the example
  (about 100 display lines) is not scripted.
- 07 with printer: the printed headings BIOPLOT FROM 7/1/1980, PLOT OF BIOF, -1.10 1.10 and 0.00
  pass; three checks expect the printer-text reading (known difference, ../README.md): the
  colon of `BIRTHDATE:` is read as `#`, and the arrows of `X <UNITS= 1.> ↓` and
  `Y <UNITS= 1.> →` are read as `f` and `r`. The plot rows are graphics and are not checked.
  The dates are keyed in because a new calculator has no previous dates for the back arrow.
- 07 examples 1 and 2: the manual prints 9 R/S after `C R/S`; 10 are needed to get back to the
  BIR=M.DDYYYY? prompt.
- Transient displays (BIRTHDATE:, ROLLING, YOU WIN, 0 DAYS OUT as a one-second message ...) are
  not checked; the script checks the steady display after each key.
- Long prompts show as their last 12 characters; checks use the shown text.
