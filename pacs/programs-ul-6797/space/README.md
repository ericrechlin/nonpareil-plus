# HP-67/97 Users' Library Solutions: Space Science

- Manual: `pacs/manuals-ul-6797/hp6797-ul-space.pdf` (64 PDF pages)
- SHA-256: `a7fa54b53f5de9e9ed489285d1b853abd44f595e4b9af627cf599b27f1165f59`
- Title (cover): "HP-67/97 Users' Library Solutions: Space Science" (HP part "HP07 111P97" on the front)
- Part number and date (back cover, PDF page 63): "Reorder No. 00097-14028 Printed in U.S.A. 00097-90203 Revision C 12-78"
- Book page N is PDF page N + 6. The table of contents (PDF page 4) lists 8 programs; the book holds 10: Kepler's Equation (pages 43-49) and
  Orbit Determination by the Method of Gauss (pages 50-54) are not in the table of contents (the back cover says "10 programs in Space Sciences").

Forms headed "67 Program Listing" carry HP-67 codes (all but 04, 05, 10, which are HP-97 printer tapes). Programs 03 and 04 keep the planetary
constants on a second card side; they are keyed by the script like the data cards of the other books. Programs 06, 08 and 09 are one program on
two card sides (listings I and II) and are transcribed as one listing. No program here needs a second program card.

| NN | Title | Book pages | Steps | Model | Verification |
|----|-------|-----------|-------|-------|--------------|
| 01 | Precession of Right Ascension and Declination | 1-5 | 177 | 67 | example page 2; FAILING: T of problem 2 printed 0.7563, program 0.7583 (note 1) |
| 02 | Local Sidereal Time and Obliquity from Local Standard Time | 6-10 | 189 | 67 | example page 7; FAILING: obliquity printed 22.2633, program 23.2633 (note 2) |
| 03 | Horizon Distance and Great Circle Distance (Space Science and Technology No. 1) | 11-15 | 94 | 67 | examples pages 12-13 |
| 04 | Vis Viva and Path Angle Relations (No. 2) | 16-20 | 100 | 97 | example page 17; FAILING: max focal radius printed 318854.2098, program 314854.2098 (note 3) |
| 05 | Ballistic Missile Range (No. 4) | 21-26 | 201 | 97 | examples page 23 (three problems) |
| 06 | Celestial Position | 27-32 | 207 | 67 | example page 29; FAILING only in the sign of one value (note 4) |
| 07 | Binary Star Ephemeris | 33-37 | 140 | 67 | example page 35 |
| 08 | Precession and Galactic Coordinates | 38-42 | 204 | 67 | example page 39 |
| 09 | Kepler's Equation (No. 5) | 43-49 | 157 | 67 | example page 45 |
| 10 | Orbit Determination by the Method of Gauss | 50-54 | 217 | 97 | example page 51 |

Notes:

1. 01: the book prints T = 0.7563 for JD 2442716; (2442716 - 2415020.313)/36524.22 = 0.7583, which the program shows; the book's results that follow agree with the program. Kept as printed.
2. 02: the obliquity of the sample problem is printed 22.2633; the program gives 23.2633 (23 deg 26'33", the true mean obliquity in 1974). The sidereal times pass. Kept as printed.
3. 04: the maximum focal radius is printed 318854.2098; the program and a + (a/sin phi) sqrt(sin^2 phi - 1 + e^2) give 314854.2098. Kept as printed.
4. 06: after A the book prints "7." where the program shows "-7." (the declination entered as -7d20'55.33"); everything else passes. Kept as printed. The program has two LBL C (steps 106 and 165) as printed.
5. 03, 04, 05: the planetary constants card is keyed by the script (P<>S is f CHS on the 67, f CLx on the 97), and the body is picked with STO I, RCL (i); the 67/97 scripts differ there and are hand-written.
6. 03: step 048 reads "f GTO A" with the code of f GSB A; 03 and 09 print "g RAD" with D->R code and "g H.MS"; kept as printed (comments on the steps).
7. 05: steps 062, 085, 138, 170 are "GTO 0" with no LBL 0 (after RTN, never reached). The examples reload the data card for problem III as the book says.
8. 07: B asks for a data card (MERGE) or keyed parameters; the script keys them (no card). The listing's "GTO i" entries carry the code of GTO 1 and are transcribed GTO 1.
9. 08: the constants card list prints RD as -1.183333337-8 while the register diagram on page 41 reads -1.183333333; the list was keyed.
10. 09: step 065 is printed "GTO-3" with the code 33-03 (STO 3); transcribed GTO 3 (22 03) because the program fails the example with STO 3 and reproduces every printed value with GTO 3. Step 100 is printed without a code and is 61 (+). The listing is typewritten.
11. 10: the printer tape gives t2 as 15.03953260 but the text 15.0395328; the book's result reproduces with 15.0395328. Example checked on the final stack (x-dot, y-dot, z-dot).

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p9, 02 p14, 03 p20, 04 p25, 05 p30, 06 p36,
07 p40, 08 p46, 09 p52, 10 p58. Every program draws a card; the detector also lists p43 (07) and p48 (08),
which are not drawings.

- 01, 02, 06, 07, 08, 10 are handwritten; 01, 02 and 10 have every key boxed (upper box in the f row).
  01 spells "Inital Epoch" as drawn.
- 03: the card is drawn empty (no title); the book's program title stands. 04, 05, 09 print a title and
  no labels; 09's two-line title is joined, and 05's three lines are set on the card's two (the "SPACE SCIENCE
  AND TECHNOLOGY No." lines are part of the drawing).
- 03, 04, 05, 09: the labels are worked out from the User Instructions table (keys, inputs and outputs) and the
  listing's labels; each block's `source:` names the page. 03's f A is the larger distance S (the listing's
  LBL a); 04's f A and f B are the path angle and r_max/r_min (LBL a, b); 05's f row takes the five inputs.
- 08: "PROGRAM CARD" is at the right of the title, after two spaces.
- LOOK cells: 01 A n (a small mark under "JD#"), 02 E n (character after the boxed R/S cut by the box),
  10 B and C lower line (handwritten letters read as γ and κ).
