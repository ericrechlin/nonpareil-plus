# HP-41 Users' Library Solutions: Games

- Manual: `pacs/manuals-ul-41/hp41-ul-games-en.pdf`
- SHA-256: `e55c509bd3d7515cbbdbb8818da1a824cde039024b3f7cd79d67071c2069fce8`
- Title: HP-41C Users' Library Solutions: Games. Part number and date as printed on the back cover:
  00041-90099 Rev. C 9/80.
- Book page n is PDF page n + 4.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Hunt the Wumpus | 1-6 | 251 | 012 | script (printed seed .1232123, 41CX: 465 bytes) | ok; only final display of each move checked (see below) |
| 02 | 3-D Tic Tac Toe | 8-15 | 432 | 026 | script (all 8 moves, 41CX) | known difference (book display column out of order, below) |
| 03 | Robot Trap | 17-22 | 245 | 014 (book: 6+) | script (seed .12569, 3 robots, 41CX) | ok |
| 04 | Hexapawn | 24-31 | 387 | 014 | script (examples 1 and 2, 41CX) | ok |
| 05 | Scatter | 33-39 | 219 | 022 | script (seed .191062, 4 atoms, 41CX) | ok |
| 06 | Flip-Flop | 41-44 | 105 | 013 | script (41CX) | ok |
| 07 | Orbital Lander | 46-51 | 259 | 015 | script (41CX) | ok; first altitude printed without separators (below) |
| 08 | Planet Lander | 53-57 | 159 | 007 | script: free fall to impact only | ok; example not steady (below) |
| 09 | Wari | 59-64 | 258 | 018 | script (seed .9977663333, 41CX) | ok; one printed typo (below) |
| 10 | Simon | 66-69 | 104 | 004 | script (seed pi) | ok; only NUMBERS? prompts and the final message checked |

Programs over about 340 bytes (all but 06, 08, 10) are keyed on the 41CX in their scripts. Every listing has
a printed `.END.`. All ten programs have a worked example, so none is formula-settled.

## Known differences

- 02 3-D Tic Tac Toe, example (page 9): the book's display column reads 322, 134, 234, 423, 232, 434, 114,
  434 for the eight keyed moves and then "334, I WIN". The calculator answers 322, 134, 234, 423, 232, 114
  (to 214), 434 (to 424), and "334, I WIN" (to 111). All eight human and eight machine moves match the book's
  final board diagrams, so the display column of the book is out of order (and has one row too many); the
  listing is transcribed as printed and the script expects what the calculator shows.
- 07 Orbital Lander, example (page 47): the book prints the first altitude as "A=100000.00 M"; the
  program (flag 29 clear) shows "A=100,000.00 M" like every other line. The angle character (byte 1E) shows as `?`.
- 09 Wari, example (page 60): the book prints "B 6,6,0,2,6,6," (trailing comma) after "2 A", R/S; the
  calculator shows "B 6,6,0,2,6,6". All other displays agree.

## Examples that cannot be checked as printed

The games run through AVIEW/PSE sequences or flash displays, and the book keys the next move during a
pause, so only steady displays are checked:

- 01 Wumpus: the program does not stop after each warning (the book shows R/S presses); the last display of
  each move is checked. Text steps 52/54/56 carry a trailing space, so the calculator shows "6- 1, 7, 15"
  where the book prints "6-1,7,15".
- 08 Planet Lander: every status line is a timed PSE and the burn has to be keyed in the one-second ZERO...
  pause, so no book display is steady. The script runs a no-burn game (g = 5.32 as in the book's example) to
  impact and checks "VF=-551 F/S" (-sqrt(500^2 + 2*5.32*5000) = -550.6, computed independently).
- 10 Simon: the sequences are flashed with VIEW and tones; the script checks the NUMBERS? prompts and the
  final "YOU MISSED 1" (the seed is pi, keyed as 3.141592654).

## Printed oddities (listings kept as printed)

- The tape wraps text steps at 12 print columns, so a trailing space or a closing quote can land on the
  continuation line; trailing spaces were settled from the position of the quote on the continuation line and
  from the book's displays (e.g. Simon step 76 `"⊢, NOT "`, 3DTTT step 203 `"YOU WIN"` without one).
- The angle symbol of Orbital Lander (steps 186, 199) is written `\x1E` (byte 1E).
- Step 9 of Orbital Lander is written `4.89663E12` (printed wrapped as `4.89663` / `E12`).
- Scatter step 149 is `"⊢,"` and step 202 `"⊢ PROBES"`; Wari step 236 is `"⊢,   B="` (three spaces).
