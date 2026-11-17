# Antennas

- Manual: `pacs/manuals-ul-6797/hp6797-ul-antennas.pdf` (68 PDF pages; book page N is PDF page N+4)
- SHA-256: `7104d1e970cb11028132fb98cb220b097cc192cdf068c299c81cf1f18a5d8f9b`
- Title as printed (cover): HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions, Antennas
- Part number and date as printed (back cover, PDF page 68): Reorder No. 00097-14021 Printed in U.S.A. 00097-90196 Revision D 4-79

Fourteen programs (table of contents, PDF page 4). Twelve listings are "97 Program Listing" forms
carrying an HP-97 printer tape (in `97/`, with generated `67/` twins); 04 and 06 are handwritten
"67 Program Listing" forms with HP-67 key codes (in `67/`, with generated `97/` twins). Each
program fits on one card side.

| NN | Title | Book pages | Steps | Model | Verification |
|----|-------|-----------|-------|-------|--------------|
| 01 | Loaded Vertical Antennas | 1-4 | 84 | 97 | example p. 2 (both problems) |
| 02 | Loaded Dipole Antennas | 5-8 | 81 | 97 | example p. 6 |
| 03 | Gain of a Horizontal Rhombic Antenna at Zero Azimuth | 9-13 | 198 | 97 | example p. 10 (97 also checks the printed input and the four printed gains) |
| 04 | Azimuth Pattern of Cylindrical Array of Antennas | 14-18 | 100 | 67 | FAILING: example p. 15; all 20 values pass except one, written -226.26 where the program shows -266.26 (a slip in the handwritten solution, see below) |
| 05 | Colinear Antenna Gain and Pattern | 19-23 | 220 | 97 | example p. 20, problems (1) and (2); the 97 also checks problem (3)'s 3 dB plot (19 lines) and printed gain |
| 06 | Beam Pattern for Uniform Array | 24-27 | 66 | 67 | example p. 25 (97 also checks the three printed values) |
| 07 | Radar Antenna Beamwidth and Gain | 28-31 | 84 | 97 | example p. 29 (problems 1 and 2) |
| 08 | Antennas | 32-36 | 98 | 97 | example pp. 33-34 (problems 1-4) |
| 09 | Parabolic Antenna Calculations | 37-40 | 95 | 97 | example p. 38 (problems A and B) |
| 10 | RF Path Loss, DB | 41-45 | 124 | 97 | example p. 42 (the data card's constants keyed in, see below) |
| 11 | Antenna Gain or Power of a Remote Transmitter | 46-49 | 58 | 97 | example p. 47 (problems 1 and 2) |
| 12 | Planar Phased Array Radar Beam Positions | 50-53 | 84 | 97 | example p. 51 (problems 1a-d and 2a-d) |
| 13 | Radar Parameter Unit Conversions | 54-57 | 82 | 97 | example p. 55 (problems 1-6) |
| 14 | (Television) Antenna Length and Channel Frequency | 58-61 | 84 | 97 | example p. 59 (problems 1-4) |

## Notes

- **SET STATUS keyed.** 03 (FIX 4, flag 1 on), 05 (RAD, FIX 3) and 09 (FIX 1) do not set these
  themselves, so the scripts key them first; their 67 scripts are hand-written (`f DSP DSP n`,
  `h RAD`, `h SF`, `h ST I`). 08's listing page has no SET STATUS box; its example runs from
  power-on.
- **Printer output.** 03, 05, 06 and 10 print their results; the 97 scripts set the printer to MAN
  (`switch: 1 0`) and check the tape with `print:` lines, the hand-written 67 scripts check only
  what the display shows (PRINTx is a pause on the 67).
- **01.** The solution keys `[RTN] [R/S]` (the f a initialisation at step 001) and `55[B] [C]`: C
  stores the 55 still in X. The 67 script keys h RTN as `h GTO`.
- **02.** The solution prints "1.8[C2 .1[D]" for 1.8 [C] .1 [D].
- **03.** Step 001's KEY ENTRY is faint and reads like `*LBLE`; its code 21 12 and the comment (H)
  give `*LBLB`. The book's `4.00+00` (eR printed in ENG 2) is what the 97 prints.
- **04 FAILING.** The handwritten solution gives -226.26 for the phase of face 4 at 140 deg; the
  program shows -266.26, and the two values that follow (M(140) = 2.01, 2.01 / 3.22 = 0.62) agree
  with the book, so the listing stands and the book's value is kept. The solution also keys
  "0.02 [↑] 0 [R/S]" for face 1's amplitudes (the feed table gives A1 = 1.0); keyed as printed, and
  the later values agree. The table of contents spells the title "AZIMITH".
- **05.** B with an array runs longer than the 30 s a display or print check waits, so the
  scripts give it `wait:` time. Problem (3)'s plot lines are read from the book's picture of the
  tape (each line's 8, pencilled in the book, marks the level in 3 dB steps); the 1 dB / 2 deg plot
  is shown only up to 20 deg in the book and is not scripted. The 67 script checks problems (1)
  and (2) only.
- **06.** The handwritten multiply sign looks like "X" and is transcribed as ×. Problem 3 shows
  each R with a PRINTx (a pause on the 67); both scripts check the last display, the 97 also the
  three printed values. The book's "0 db" is checked as 0.00.
- **07.** Solution 2 keys "[d] [B]", but there is no label d: the circular antenna is f b (LBL b
  sets flag 1, User Instructions step 3), keyed `f B`.
- **08.** Step 056 ("1", 01) is half covered by the REGISTERS box; settled from the legible
  digits and the logic (C must leave I = 1 for the DSZ I tests).
- **09.** The solution gives only answers; the keys come from the User Instructions (page 39).
  Step 4 shows only "B" in the KEYS column; from the card's labels and LBL b (efficiency) it is f B.
- **10 (data card).** The User Instructions load ten constants into S0-S9 from a data card. The
  scripts key them in through P⇄S, with the values of the equations on page 41 (41.87,
  1.033e-3, 31.1, 66.2, 1070, 7500, 2.68e-3, 28.34, 0.879, 3.78e-3); the register table on page 44
  writes S1 and S8 rounded (1.03e-3, 0.88), which give the same 109.54. The listing's `# Note:`
  says the program needs them. The 67 script is hand-written (P⇄S keys, no print lines).
- **12.** The book writes `.55` and `-18.1`; the scripts expect FIX 2's 0.55, -0.35 and -18.10.
- **13.** Each conversion ends with RTN at step 005; the next R/S runs step 006 (SF2, R/S), which
  sets the reverse flag, so the book's "1 [R/S][A]" and "100 [R/S][D]" give 57.30 and 328.08.
  The User Instructions' KEYS column on page 56 is printed a row off; the scripts key the
  Solution's keystrokes.
- **14.** The step-number column on page 61 is faint; the steps run 001-084 with no gaps.

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 7, 11, 15, 20, 25, 30, 34, 39, 43, 47, 52, 56, 60, 64; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 14 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 04: hand lettering; the first label reads N↑θ_{f}↑R.
- 05: the third f label is a degree sign (or slashed zero) over /STEP.
- 08: "Initialize A" starts in the fourth column and runs over the fifth.
- 13: a small retouching mark sits over the arrow of the first label.
