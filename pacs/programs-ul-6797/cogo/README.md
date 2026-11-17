# COGO-Surveying (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-cogo.pdf`, 76 PDF pages,
  SHA-256 `16ebc23397155233c5f85a344bd912879dc5ade401892f2599022447a96a049f`.
- Title as printed (cover): "HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions / COGO-Surveying".
- Back cover: "Reorder No. 00097-14020 Printed in U.S.A. 00097-90195 Revision C 7-78".
- Book page N is PDF page N + 4. Table of contents on PDF page 4. Book pages 1-6
  (PDF 5-10) are the general description and the "General COGO" User Instructions
  that every program refers to; they hold no listing.

Twelve programs (COGO-01 ... COGO-12; COGO-09 is on two cards, so 13 listings).
Every listing is a "97 Program Listing I/II" form carrying an HP-97 printer tape,
so the listings are in `97/` and the `67/` listings are generated twins. The 67
scripts are hand-written (FIX is f DSP DSP n; PRTX is a pause of about 5 s on the
67, so each checked line waits for the pauses to end before it compares).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Basic Traverse, Inverse and Sideshots | 7-11 (11-15) | 147 | 97 | sample problem, page 8 (traverse, side shots, inverse, area) |
| 02 | Bearing-Bearing Intersection & Traverse | 12-17 (16-21) | 141 | 97 | solution, page 14 (two intersections: bearing/quadrant inputs, then azimuth inputs) |
| 03 | Bearing-Distance Intersection and Traverse | 18-22 (22-26) | 143 | 97 | solution, page 19 |
| 04 | Distance-Distance Intersection and Traverse | 23-27 (27-31) | 140 | 97 | solution, page 24 (inverse A-B, intersection C, inverse C-A, area) |
| 05 | Traverse of Curve | 28-32 (32-36) | 158 | 97 | solution, page 29 (traverse A-B, curve to PT, tangent and arc, 0° deflection traverse to C; the last step, in COGO-01, is not scripted) |
| 06 | Curve Inverse and Traverse | 33-37 (37-41) | 158 | 97 | sample problem, page 34 |
| 07 | Compass Rule Adjustment | 38-42 (42-46) | 224 | 97 | sample problem (parts 1-3), page 39 |
| 08 | Rotation of Axes | 43-47 (47-51) | 131 | 97 | sample problem, page 44 |
| 09a | Crandall's Rule Adjustment (card 1) | 48-52 (52-56) | 212 | 97 | sample problem, page 49, both cards: the 09a script loads card 2 (`load:`) |
| 09b | Crandall's Rule Adjustment (card 2) | 48-50, 53 (52-54, 57) | 103 | 97 | run by the 09a script (`load:`), no script of its own |
| 10 | Transit Rule Adjustment | 54-58 (58-62) | 220 | 97 | sample problem, page 55 (parts 1-3 and area) |
| 11 | To Inscribe Curve | 59-63 (63-67) | 154 | 97 | sample problem (1)-(10), page 60; finished in COGO-01 as the book does (`load: 01 ...`) |
| 12 | Slope Shot Traverse | 64-68 (68-72) | 144 | 97 | sample problem, page 65 (results also on the 97's tape, `print:`) |

## Notes

- All programs: SET STATUS FIX 4 (06: RAD); the scripts key it first. At each
  distance (or radius) stop the program puts 10^-9 in X; the User Instructions
  write it "1.0000-09", but a number that small shows in full in FIX 4, so the
  scripts check `1.000000000-09` (comment in each script). Values the book writes
  loosely (1100, 1030, 276.03) are checked in FIX 4 (1100.0000 ...). The 180
  after A comes from the User Instructions.
- Repeated labels, kept as printed: the mode switch (`n f d`: STO I, GTO i) jumps
  to the part's own label, and the label search runs forward from there.
  01: labels 0, 1, 2 twice; 07: A and C three times, D twice; 09a: A and C twice;
  10: A and C three times. A "# Note:" on each listing says so.
- 02: R/S at the zero-distance stop traverses and stops with nothing shown in the
  book; the script presses it without a check. Page 13's table rounds point C
  (1200.6548 / 1845.3508, BC 276.0300); the solution's own displays (1200.6554,
  1845.3510, 276.0307) are checked.
- 03: step 001's KEY ENTRY reads "*LPLA" (faded B); code 21 11 settles *LBLA
  (comment on the step). The page 19 table misprints C's Northing as 1200.6458;
  the solution keys 1200.6548. R↑ is keyed `f R↓` on the 97, `h 9` on the 67.
- 04: after R1 R/S the program shows R1² (User Instructions); the solution gives no
  value, so that line is unchecked.
- 05: the SET STATUS box marks no DISP mode (n = 4 is written by ENG); the sample's
  displays are FIX 4. Step 057 is half cut off at the top of the form ("+", -55
  legible; comment). The page 29 table writes bearing AB S73°53'57"E; the solution
  keys 73.5157 (azimuth 106.0803). The book's last step (load COGO-01, inverse to A,
  area 74394.8968) is not scripted. Register 5 holds the azimuth in radians; the
  book's RCL 5, R→D, STO 5 for going on in COGO-01 is a "# Note:".
- 06: C (inverse) works in whatever angle mode it finds, so the scripts key RAD
  (SET STATUS) first.
- 07: the User Instructions (step 6) say D for the closing error, the Solution uses
  C; the script follows the Solution. There is no f a (azimuth to bearing).
- 08: f a ends PRTX PRTX (steps 112-113) with no quadrant calculation, unlike the
  other COGO programs; kept as printed with a "# Note:" (the sample does not use it).
  The Solution shows nothing after A; the script checks the Northing (1030.0000)
  the User Instructions give.
- 09: card I runs parts 1 and 2 (traverse, closing error, precision ratio); card II
  (side 1) is read with the calculator stopped, registers kept, so the 09a script
  uses `load:`. The emulator's `load:` leaves FIX 2 (a real program card would set
  its recorded FIX 4), so the script keys FIX 4 again after it. 09b step 003 reads
  like "STOE"; the code 35 06 and the register list (R6 = area) settle STO6.
- 11: COGO-11 has no inverse and no area; the book finishes with "Load COGO-01 and
  complete", so the script `load:`s program 01's listing (registers kept) and keys
  DEG and FIX 4 by hand (C and D leave RAD; `load:` leaves FIX 2). The book's
  RCL 5, R→D, STO 5 warning is a "# Note:" (its own example skips it; the inverse
  does not read R5). Step 154 is an R/S after the last RTN (12: step 144), as
  printed. The FLAGS box calls flag 1 "NON PRINT" but the program uses flag 2
  (steps 049, 094); comment. "R/S → 935.0526 (display only, ignore)" is checked.
- 12: the Program Listing Addendum (page 68) for zenith angles (9, 0, X⇄Y, - after
  step 063) is not applied; the listing is the vertical-angle version as printed
  (a "# Note:" says so). R/S prints the Northing then the Easting; the 97 script
  sets the print switch to MAN and checks all 16 printed values.

No LOOK lines: every KEY ENTRY agrees with the ROM's printer mnemonic.

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 13, 19, 24, 29, 34, 39, 44, 49, 54, 60, 65, 70; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 13 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 07: the second f label is drawn BRQ/QD (a slip for BRG/QD).
- 10: the second f label is drawn BRQ/QD, as on program 07.
