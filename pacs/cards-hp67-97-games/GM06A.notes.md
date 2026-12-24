# GM06A: Games Pac I, program 6 Space War, card 1 (SPACE WAR 1)

## Sources
- Manual: pacs/manuals-hp67-97/67-games.pdf
- Listing: L06-01/L06-02, PDF pages 152-153 (224 steps, two-sided card).
- Description, instructions and example: PDF 34-44 (manual 06-01..06-11); PDF 45 is a blank
  Notes page.
- The second program set (L06-03/04, PDF 154-155) is card 2, transcribed as GM06B.

## Card identity (PDF 34 card pictures)
- Card 1: "SPACE WAR 1", card ID GA1-06A1. A = START: s->, C = LONG SCAN, E = MOVE: θ↑r->;
  f a = ->DAYS. B, D, b-e blank.
- Card 2: "SPACE WAR 2", card ID GA1-06A2 (see GM06B.notes.md).
- Listing label table (L06-02): A Start, C Long Scan, E Move, a ->Days; 0/1/2 used,
  3 scan line, 4 10x, 5 10÷, 6 flash zeros, 7 exit move, 8 occupied?, 9 start loop.

## SET STATUS (L06-02)
Flags 0, 1, 2, 3 OFF; DEG; FIX; n = 2. Transcription uses `@fix 2`. No SCI/ENG, no non-DEG mode.

## How the two cards relate
Space War is one game split over two program cards that the player reloads alternately
("Be sure the appropriate card is loaded for each option", PDF 38). All game state is in data
registers, which a program-card load leaves intact:
- A, B, C: Alglog positions QQ.SS (card 2 sets a destroyed one to -1);
- D: Base QQ.SS; E: Kittyhawk QQ.SS (card 1 START and MOVE write E);
- R4 = 10 (card 1 only, set by START); R6 energy, R7 torpedoes, R9 Alglogs remaining (set by
  card 1 START steps 024-029, updated by card 2 torpedo/phaser/dock); R8 stardays (card 1);
- R0-R3, R5 scratch per routine; card 2 short scan uses S0-S9 via P⇄S.
Card 1 must run START first; card 2 needs A-E, R6, R7, R9 from it. Card 1 needs R4, R8 and
A-E; nothing card 2 does (Alglog := -1, R6/R7/R9 changes) alters any published card-1 output
in the example.

## Transcription notes (glyphs zoomed)
- 114: `8` (EEX 8 ÷ for the third quadrant of a scan line). Zoomed pixel crop: closed top bar
  and upper-right stroke like the 8 in step number 118; the 6 in step number 116 has an open
  top. Data flow agrees (QQ.AB4AB4AB needs /10^8 for the last pair).
- Slashed 0 vs 8: 007, 010, 121 digit 0; 080 STO0; 084/086 RCL0; 099/104/112 GSB0; 120 *LBL0;
  158 STO0; 186 RCL0; 197 GTO0; 218 *LBL0. 8: 031 digit 8, 032 STO8, 200 ST-8, 201 RCL8,
  223 RCL8 (days register per the register table). 076 DSP8 (long scan prints 8 decimals).
- Two *LBL0 (120 and 218) are printed; 197 GTO0 searches forward and reaches 218, the GSB0
  calls (099/104/112) reach 120. Label table lists 0 as "Used".
- 017 STOi (indirect) vs 011 STOI; 019 RCLI; 022 X≠Y?; 159 X⇄Y (no '?'); 154 →R.
- 069-074 `4 FIX 9 9 9 ÷` builds the constant 0.004004004 (FIX is a non-digit separator).
- Unresolved steps: none.
- Supporting cross-check only (scan decides): after normalizing mnemonics, the archive text
  listing GA1-06A1.txt in pacs/games-audit/games.zip (extracted to scratch) matches all 224
  steps of this transcription with no difference.

## Closed loop
`pac_transcription.py check`: 224 steps; ROM PRINT PRGM equals transcription: PASS.

## Examples (GM06A.examples) — PDF 39-44, seed .63154897 (deterministic)
Only the card-1 steps of the example, run in order on card 1 alone (card-2 steps skipped; why
that cannot change these outputs is in the file header):
| PDF | keys | expected | HP-97 | HP-67 |
|---|---|---|---|---|
| 39 | .63154897 A | 50.53 | PASS | PASS |
| 39 | C (last printed line left in X) | 40.00400400 | PASS | PASS |
| 40 | 45 CHS ENTER 5.5 E | 14.62 | PASS | PASS |
| 40 | C | 4.00400410 | PASS | PASS |
| 41 | 45 CHS ENTER 2 √X E (`press 31,54/54`) | 5.62 | PASS | PASS |
| 41 | 90 ENTER 1 E | 15.62 | PASS | PASS |
| 42 | 0 ENTER .6 E | 15.68 | PASS | PASS |
| 43 | 90 ENTER 5 E | 65.68 | PASS | PASS |
| 44 | C | 55.00400400 | PASS | PASS |
9/9 on the keyed HP-97 and on the ROM-written card reloaded into fresh HP-97 and HP-67.

## Printed outputs (GM06A.outputs, setups GM06A.setup, GM06A.m1.setup, GM06A.m2.setup)
All nine published long-scan lines checked: 60.00400400/50.00400400/40.00400400 (PDF 39),
24.00400400/14.00400401/4.00400410 (PDF 40), 75.00400400/65.00410400/55.00400400 (PDF 44).
HP-97: actual paper 3/3 starred rows for each of the three scans, PASS. HP-67: ordered pause
displays 3/3 each, PASS. Card stamped only into scratch.

## Not used / not checked
- ->DAYS (f a): no published value in the example.
- Flashing zeros (out of stardays) and lost-in-space edge behaviour: no published example.
- START's positions are the program's own generator from the published seed (deterministic);
  no randomness quality or timing claim is made.

## Open points
- The full two-card example chain with exact keystrokes and page citations is the
  CARD CHAIN comment block at the end of GM06A.examples.
