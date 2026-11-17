# Aircraft Operation (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-aircraft.pdf`, 72 PDF pages,
  SHA-256 `5815e31e0b1a1ac2c01253ce0909c69f74f31f149a2547b0705aadd196ba7830`.
- Title as printed (cover): "HP-67/HP-97 Users' Library Solutions / Aircraft Operation"
  (back cover: "AIRCRAFT OPERATION").
- Back cover: "Reorder No. 00097-14001 Printed in U.S.A. 00097-90176". No date or
  revision is printed on the cover or the back cover.
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan. All
fourteen listings are HP-97 printer tapes on forms headed "97 Program Listing I",
so the KEY ENTRY column is the printer's own mnemonic.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Aircraft Flight Plan With Wind | 1-7 (5-11) | 82 | 97 | sample problem (four legs), pages 2-5 |
| 02 | Flight Management | 8-11 (12-15) | 43 | 97 | sample problem, page 9 |
| 03 | Predicting Freezing Levels | 12-15 (16-19) | 66 | 97 | sample problem, page 13 (Celsius; the Fahrenheit wet branch has a printed error, see notes) |
| 04 | General Aircraft Weight and Balance | 16-19 (20-23) | 58 | 97 | sample problem, page 17 (the fuel line the keystrokes leave out is keyed from the table) |
| 05 | Pilot Unit Conversions | 20-23 (24-27) | 62 | 97 | sample problems 1-4, page 21 |
| 06 | Turn Performance | 24-28 (28-32) | 50 | 97 | sample problem (30 and 45 degree bank), pages 25-26 |
| 07 | Rate of Climb and Descent | 29-32 (33-36) | 65 | 97 | sample problems 1-2, page 30 (the "See Displayed" values) |
| 08 | Head Winds and Cross Winds | 33-36 (37-40) | 35 | 97 | sample problems 1-2, page 34 |
| 09 | Flight Planning and Flight Verification | 37-42 (41-46) | 74 | 97 | parts 1 and 2, pages 38-40 |
| 10 | Determining In-Flight Winds | 43-46 (47-50) | 74 | 97 | sample problem, page 44 |
| 11 | Standard Atmosphere | 47-52 (51-56) | 149 | 97 | sample problems 1-2, page 49 |
| 12 | Mach Number and True Air Speed | 53-57 (57-61) | 122 | 97 | sample problems 1-2, page 54 |
| 13 | True Air Temperature and Density Altitude | 58-61 (62-65) | 81 | 97 | sample problems 1-2, page 59 |
| 14 | Lowest Usable Flight Level | 62-65 (66-69) | 39 | 97 | sample problem, page 63 |

## Notes

- Display formats. The books' DSP 0 results are written without the decimal
  point (240 is `240.`), and FIX 2 / DSP 4 results as shown on the display
  (2000 is `2000.00`, 10.32 is `10.3200`). Each script comments its reformatting.
- 01: the SET STATUS n is a handwritten stroke (read as 1); step 003 sets DSP 2.
- 02, 07: keyed digits set flag 3; the labels test it (F3?) to tell an input
  from a request to calculate, so the scripts key exactly the book's sequence.
- 03: a printed error. The Fahrenheit wet branch (E with flag 1 clear, steps
  042-054) keys 2.7 and has no divide after it (compare steps 019-022, 3.6 ÷).
  On the page the code 07 of step 048 is struck out by hand and "÷" written
  beside it, marking the missing ÷. The listing is kept as printed (as printed,
  that branch computes Alt + (T-32) × 2700); the book's example uses the
  Celsius branch and passes.
- 04: the book's keystrokes leave out the fuel (weight 120, arm 25) that its
  table lists and its answers include (without it the sums are 1505 and 21035).
  The script keys "120 A 25 B" from the table. Step 008 has a handwritten mark
  beside it; the tape is faint and was read at 300 dpi.
- 07: the book's answers read 443.79 ft/min and 2.47 n.m.; its "See Displayed"
  column gives 443.78 and 2.53 (15 - 12.47), which the script checks.
- 08: the SET STATUS box is blank; f e (step 030), keyed first in the example,
  sets DSP 2 and DEG and clears the registers.
- 10: SET STATUS has flag 1 ticked ON (flags 0, 2, 3 off, DEG, FIX, n = 4); step 003 also sets it.
- 11: the book's last keystroke is SCI, `g DSP` on the 67, so the 67 script is
  hand-written. The book's 1.38 x 10^-4 is checked as `1.38 -04`.
- 12: SET STATUS is blank; the example runs in the power-on state. Problem 2's
  text is struck through by hand on page 54, but its printed solution (1.10 and
  657.42) is checked and passes.
- 12 step 025, 14 step 038: the tape's faint "+" looks like "÷"; the code -55
  and the formula both say +, recorded in a comment on the step.
- 13: the book keys problem 1 on one line with two results (T -22.21, then
  DALT 7852.96); the script checks each.
- 14: the form's LABELS table swaps C and D (C "RCL ASET", D "→LUFL"); the
  listing and the User Instructions both have C compute the flight level and D
  recall the setting. The script follows the listing (comment in the .txt).

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 10, 14, 18, 22, 26, 31, 35, 39, 45, 49, 54, 59, 64, 68; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 14 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 04: above column B two lines are drawn over the key row's ARM: →CG (retouched by hand) and →ARM.
- 11: the last label is P/P_{0} struck out by hand with a ρ written above it; read as ρ/ρ_{0}.
