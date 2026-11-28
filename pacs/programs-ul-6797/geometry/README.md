# Geometry (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-geometry.pdf`, 64 PDF pages,
  SHA-256 `a7bd10699a2b59aaae09e83246f4c3084c7796f9b0102ea1150079005404131d`.
- Title as printed (cover): "Hewlett-Packard HP-67/HP-97 Users' Library Solutions / Geometry".
- Back cover: "Reorder No. 00097-14007 Printed in U.S.A. 00097-90182". No date or
  revision is printed anywhere in the scan.
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. Programs 1-9 are HP-97 printer tapes
(forms headed "97 Program Listing"); program 10 is a printer tape on a "67
Program Listing" form with HP-67 key codes written in by hand.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Sine Plate Solutions | 1-7 (5-11) | 116 | 97 | sample problems, pages 2-4 (coordinates of a point, inclined hole, sine bar 1-3) |
| 02 | V Notches and Long Radii | 8-13 (12-17) | 172 | 97 | V notch samples 1-2 and long radii samples 1-2, pages 9-10 |
| 03 | Internal and External Tapers | 14-19 (18-23) | 149 | 97 | FAILING: samples 1-4, pages 15-16, pass except sample 3's x = .28008, which is .2800876 (FIX 5: 0.28009); see notes |
| 04 | Points of Tangency With Circles and Arcs | 20-25 (24-29) | 159 | 97 | samples 1-3 with the optional outputs, pages 21-22 |
| 05 | Line-Line Intersection/Grid Points | 26-32 (30-36) | 180 | 97 | examples 1-3, page 28 (x printed on the 97) |
| 06 | Points on a Straight Line | 33-36 (37-40) | 108 | 97 | the example, page 34: six points in manual mode, again in auto mode (printed on the 97), P0 and P-1 at request |
| 07 | Grid of Points: Calculates All Points | 37-41 (41-45) | 163 | 97 | the example, page 38: six points in manual mode, again in auto mode (printed on the 97) |
| 08 | Grid of Points: Calculate Discrete Points | 42-45 (46-49) | 77 | 97 | the example, page 43: the four table points in manual mode, two in auto mode (x printed on the 97) |
| 09 | Tangent Circle to Two Straight Lines With a Given Radius | 46-51 (50-55) | 114 | 97 | the sample problem, page 48 (above, below, left, right) |
| 10 | Distance Between Lines in Space | 52-56 (56-60) | 124 | 67 | the sample problem and its repeat, page 53 |

## Notes

- Printed output. Where a program prints (PRTX on the 97, a pause on the 67),
  the 97 script sets the print switch to MAN and checks the printed lines with
  `print:`; the 67 script is hand-written without them, checks the steady
  display and waits out the pauses. The book writes many results to fewer or
  more places than the form's display setting; the scripts switch the display
  (FIX n) to the places the book gives before comparing.
- 01: the book gives y = 1.186 (three places); the program prints 1.1864 in
  FIX 4, and the script checks 1.186 in FIX 3. Sample 3's 21 deg 12' 41" is
  converted with HMS→ (H←) before f E, as the book's keystrokes do.
- 02: steps 112 and 122: the second digit of the codes of STO0 / RCL0 is
  blurred toward a 6 in the scan; the tape's mnemonics (the tape prints both
  from one byte) and "Registers: 0 Used" settle 35 00 / 36 00 (comments on the
  steps). Sample 2 prints 1111111111 (the program's flag for phi = 0) as
  "1111111111." on the 97.
- 03: the form leaves DISP blank. Sample 3 (page 16): the book gives
  x = .28008"; x = a - r - r cot(theta) with tan 2 theta = h/(b - a) from the
  page 16 equations is 0.2800876 (the book cut it off rather than rounding),
  and both calculators show 0.28009 in FIX 5. Kept as printed: that one check
  fails on both models; phi = 23.106 and x in FIX 3 (0.280) pass.
- 06, 07: the end of a run is a display of flashing zeros (DSP 9, a PSE loop);
  the scripts stop it with R/S. 06's manual run counts I down to zero, so the
  script keys the line in again before the auto-mode run (page 35 step 12).
- 07: steps 061-062 (*LBL3, GSBb) are faded on the tape; their codes (21 03,
  23 16 12) and GTO3 at step 076 settle them (comments on the steps).
- 09: step 088 is printed X⇄Y (-41), which makes GTO3 at step 089
  unconditional: f b always takes y from line 2, and steps 090-097 (y from
  line 1) are never reached. Someone has written "X>Y" by hand beside the step
  in the scanned copy. Kept as printed (a `# Note:` says so); the example's
  line 2 is not vertical, so it passes. f b also overwrites line 2's
  registers, so the script keys in Rf and both lines again for each of the
  four cases (page 49: "for a new case go back to 2").
- Sync checks. Where a key only stores input (A in 01-05 and 09, f A in 05,
  the first line's key in 09), the script checks whatever it leaves in the
  display so that the next key waits for the program to stop; those values
  are the program's, not the book's (comments in the scripts say so where
  they are not obvious).

No LOOK notes: every KEY ENTRY agrees with the ROM's printer mnemonic for its
key code.

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 9, 02 p. 15, 03 p. 21, 04 p. 27, 05 p. 33, 06 p. 39, 07 p. 43,
08 p. 48, 09 p. 53, 10 p. 58. Program 10 is hand-lettered.

- Program 05 draws a second card on PDF page 34: blank (no title, no labels), so it is not a block of its own.
- The detector's second drawing for program 06 (foot of PDF page 39) is the program form's label grid, not a
  card; the card is at the top of the page.
- Programs 01 and 02 draw two rows in a column; the upper is the f row, the lower the n row.
- LOOK cells: 01 the Greek letter in the fourth and fifth n labels (α, or ∝); 05 the first n label (overprinted
  by the card edge) and the last n label (subscripts cut off).
- Every program has a drawing.
