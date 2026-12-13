# Aeronautical Engineering

- Manual: `pacs/manuals-ul-6797/hp6797-ul-aero.pdf` (52 PDF pages; book page N is PDF page N+4)
- SHA-256: `db7ab3744538dcfccc2b623f195323e745544f2eb11edb97d5081fb917e38738`
- Title as printed (cover): HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions, Aeronautical Engineering
- Part number and date as printed (back cover, PDF page 52): Reorder No. 00097-14036 Printed in U.S.A. 00097-90211 Revision B 1-78

Ten programs (table of contents, PDF page 4). Every listing is a "97 Program Listing" form carrying an
HP-97 printer tape, so the listings are in `97/` and the `67/` listings are generated twins. Each
program fits on one card side.

| NN | Title | Book pages | Steps | Model | Verification |
|----|-------|-----------|-------|-------|--------------|
| 01 | Properties of Air | 1-4 | 95 | 97 | example p. 2 |
| 02 | Theoretical U.S. Standard Atmosphere Temperature and Pressure Below 35,332 Ft. | 5-8 | 88 | 97 | example p. 6 (problems 1 and 2) |
| 03 | Aircraft Flyover Acoustic Tone Doppler Shift | 9-12 | 85 | 97 | example p. 10 (theta = 45, 90, 135 deg) |
| 04 | Isentropic Flow for Ideal Gases | 13-18 | 159 | 97 | example p. 15 (examples 1 and 2; 97 also checks f b's printed tape) |
| 05 | Normal and Oblique Shock Parameters for Compressible Flow | 19-22 | 89 | 97 | FAILING: example p. 20; all pass except problem 2's PT2/PT1, printed ".30" where the program shows 0.03 (a printed error, see below) |
| 06 | Oblique Shock Angle for Wedge | 23-27 | 175 | 97 | example p. 24 |
| 07 | Mach Number and True Airspeed | 28-31 | 92 | 97 | example p. 29 |
| 08 | Take-Off Run vs Density Altitude | 32-35 | 86 | 97 | example p. 33 |
| 09 | True Air Temperature and Density Altitude | 36-39 | 87 | 97 | example p. 37 (problems 1 and 2) |
| 10 | Aircraft Climb | 40-44 | 83 | 97 | example p. 42 (the "10 [ENTER] 10.50" echo is not checked, see below) |

## Notes

- **Display format.** Where the book's text differs from what the program's display setting shows,
  the script expects the display, with the book's text in a comment: 01 (E: 759.70 vs 759.7000,
  FIX 4 left by A-D), 02 (problem 2: -56.5000 and 216.6600 vs DSP 6), 03 (band numbers 29 / 28 shown
  29.00 / 28.00), 08 (11094 and 3461 shown 11094. and 3461. under DSP 0).
- **SET STATUS keyed.** 04 (FIX 3) and 06 (FIX 4) do not set their display format themselves, so
  the scripts key it first; the 67 scripts of 04 and 06 are hand-written (`f DSP DSP n`; 06's `x²`
  is `g 9` on the HP-67).
- **02.** The User Instructions say `GTO 1` / `GTO 2`, but the listing's labels are f a (U.S.
  standard values) and f b (psi), as the solution keys; the solution keys "3000[D]" for the
  30,000-foot problem, keyed 30000 (4.364107 psi is the 30,000-foot value). The 67 script is
  hand-written (`h RTN` for the 97's `RTN`).
- **03.** f0 for theta = 90 and 135 deg is given only to the hertz in the table (695, 595), so
  those two displays are not compared.
- **04.** LBL 0 appears four times; each GTO 0 goes to the next LBL 0 below it, as printed. The 97
  script checks f b's printed tape with the printer in MAN; the 67 script is hand-written without
  print: lines.
- **05 FAILING.** Problem 2 prints PT2/PT1 = ".30", but the next line, 64 x PT2/PT1 = 1.62 psi,
  makes it about 0.025, and the program shows 0.03 (then 1.62, which passes). The listing was
  re-read against PDF page 26; the book's .30 is kept. The solution also prints "6.23 [STO] [ ]"
  with the register box empty; M1 is R1 (User Instructions step 8), keyed STO 1. The C output is
  labelled "(P2/P1)" in the solution; it is rho2/rho1.
- **07.** Step 079's KEY ENTRY `9` is faint on the tape (it reads like a 3); its code is 09 and the
  formula is TAS = 39 M ...
- **08.** The solution's "[STD]" is STO (User Instructions step 2).
- **10.** The User Instructions speak of a program card 1 (aircraft data, R1-R4) and card 2; the
  book prints one 83-step listing, and the script keys the data into R1-R4 as the solution does.
  The solution shows 10.50 after "10 [ENTER]", which can only show 10.00; that keyed-input echo is
  not checked (the book's other echoes, 11.50 and 3.50, are).

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 7, 11, 15, 20, 25, 29, 34, 38, 42, 47; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 10 programs.

04 is HP's own Mechanical Engineering Pac card ME1-21A, "ISENTROPIC FLOW", which the book prints pasted into the
page (white on black). Its white squares decode to 223 = 40 x 5 + 23, so the block gives `pac: 5` and `card: 23`
and the card draws those squares. The pac card also prints a gold f row and its ID, which the book's black-and-white
picture does not show; neither is added.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 04: the double-headed sign before each label and the "*" and "sub" of the last label are tiny.
- 06: the single label reads σ.
- 10: a lone "1" is drawn at the upper right of the card.
