# Energy Conservation (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-energy.pdf`, 60 PDF pages,
  SHA-256 `92b4e123d9922ee1962cc97c0402088707b90f1b817561e2a564321f6f147044`.
- Title as printed (cover): "HEWLETT-PACKARD / HP-67/HP-97 / Users' Library Solutions / Energy Conservation".
- Back cover: "Reorder No. 00097-14029 Printed in U.S.A. 00097-90204" (no revision or date printed).
- Book page N is PDF page N + 6. Table of contents on PDF pages 4-5.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. All forms are "97 Program Listing" with
HP-97 key codes; the HP-67 listings are generated twins.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Air Cooling System Design | 1-5 (7-11) | 91 | 97 | FAILING: solution, page 3: three of four outputs pass; the first is printed 0.9882 where the program shows 0.9982 (a printed error, see notes) |
| 02 | Black Body Thermal Radiation | 6-13 (12-19) | 196 | 97 | examples 1-2, pages 9-10 (ENG 3) |
| 03 | Economic Insulation Thickness | 14-17 (20-23) | 80 | 97 | sample problems A and B, page 15 |
| 04 | Heat Transfer Through Composite Cylinders and Walls | 18-22 (24-28) | 56 | 97 | examples 1-2, page 20 |
| 05 | Steady State Conductive Heat Transfer, Heat Load and Logarithmic Mean Temperature Difference | 23-26 (29-32) | 86 | 97 | sample problem, page 24 |
| 06 | Sun Altitude, Azimuth, Solar Pond Absorption | 27-30 (33-36) | 83 | 97 | sample problem, page 28 |
| 07 | Total Daily Amount of Solar Radiation | 31-34 (37-40) | 74 | 97 | sample problems (1)-(3), page 32 |
| 08 | Temperature or Concentration Profile for a Semi-Infinite Solid | 35-39 (41-45) | 73 | 97 | examples 1-2, page 37 |
| 09 | Transient Temperature Distribution in a Semi-Infinite Solid with Convection Boundary Condition | 40-43 (46-49) | 79 | 97 | sample problem, page 41 |
| 10a | Conservation of Energy (card 1) | 44-50 (50-56) | 85 | 97 | example 1, page 46 ("Using card 1", English units) |
| 10b | Conservation of Energy (card 2) | 44-49, 51 (50-55, 57) | 60 | 97 | examples 2-3, pages 47-48 ("Using card 2", SI units) |

## Notes

- 01: a printed error. The Solution(s) box gives 0.9882 for `72 A 85 B 250 C D`;
  the Sample Problem text on the same page gives P1N = 0.9982 kW, and the formula
  (P = V (t2 - t1) / (5.974 (t2 + 460)) = 250 x 13 / (5.974 x 545) = 0.99820)
  agrees with the program's 0.9982. Kept as printed in the script (failing).
- 02: SET STATUS ENG 3; the 97 script keys ENG DSP 3, the 67 script (hand-written)
  h DSP DSP 3. The integrations (E, f e) are given 300 s of emulated time.
- 04: labels A, D and E each occur twice, as printed. Example 2 starts with RTN
  (the 67 script, hand-written, keys h GTO for h RTN).
- 05: the book writes Q as 37568700; the FIX 2 display is 37568700.00.
- 08: the last step of example 2 is RCL 7 ->H.MS ("approximately 4 hr. 10 min."),
  checked as the FIX 2 display 4.10; ->H.MS is keyed by code (`f #35` on the 97,
  `g #74` in the hand-written 67 script).
- 09: SET STATUS FIX 4 (the "4" in the n cell is written over the ENG box; FIX is
  checked, and the outputs have 4 places). Step 004's code reads "36 66" (a
  smudged 0); KEY ENTRY RCL6 settles 36 06 (comment on the step). The script
  presses A, B, C, D one at a time with waits (the book gives only D's x-bar).
  The book's T = 688.40 has 2 places: the script keys DSP 2 to check it.
- 10: "a two card set": card 1 for English units, card 2 for SI units, two
  separate programs (each read alone, not one program continued on a second
  card); each has its own script. The card 1 form has no SET STATUS box (FIX 2
  is taken from card 2's form). As printed, card 2's E (steps 050-055) does not
  add a nonzero energy term to the total (no GTO 1); the examples use E only to
  read the total. Example 3's 20000 (kg/s) is the FIX 2 display 20000.00.

No LOOK notes: every KEY ENTRY matches the ROM's printer mnemonic for its code.

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 10, 02 p. 17, 03 p. 22, 04 p. 27, 05 p. 31, 06 p. 35, 07 p. 39,
08 p. 44, 09 p. 48, 10a and 10b p. 55 (the two cards side by side, English left, SI right).

- The detector found no drawing for 04, 08, 10a, 10b: their cards are small and carry no black tabs (04, 08,
  10a, 10b); found by rendering the pages. The five labels are placed in the columns by their even spacing.
- Program 09 draws no title; "T(x,θ)" is small above the first label and is put in the f row; the book's
  program title is the title.
- On the 10a/10b cards a ▼ is printed above the symbol above its unit; the ▼ is the f row and the symbol over
  the unit a stacked n label.
- LOOK cells: 02, the second, third and fourth n labels (bottom of the drawing cut off by the card edge).
- Every program has a drawing.
