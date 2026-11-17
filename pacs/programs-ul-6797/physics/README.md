# Physics (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-physics.pdf`, 76 PDF pages,
  SHA-256 `025f825d80f15fe0054c59f23cb0289b185d84fb427962e6766d247f1979a2ea`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / Physics".
- Back cover: "Reorder No. 00097-14015 Printed in U.S.A. 00097-90190" (no date or
  revision is printed).
- Book page N is PDF page N + 4. Table of contents on PDF page 4. PDF pages 73-74
  are blank NOTES pages, 75 an advertisement, 76 the back cover.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. Where the KEY ENTRY as printed differs
from the ROM's mnemonic for the same code, the entry is kept as printed and a
`# ...` comment on the step says why (see the LOOK notes below).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Black Body Thermal Radiation | 1-8 (5-12) | 196 | 97 | examples 1-2, pages 4-5 |
| 02 | Black Hole Characteristics | 9-12 (13-16) | 97 | 67 | solutions 1)-2), page 10 |
| 03 | Special Relativity Conversions | 13-16 (17-20) | 112 | 67 | solutions 1)-4), page 14 |
| 04 | Three Dimensional Special Relativity | 17-21 (21-25) | 162 | 67 | sample problem, page 18 (the *** values printed on the 97) |
| 05 | Einsteins Twin Paradox | 22-26 (26-30) | 102 | 97 | FAILING: solution, page 24: 4 of 5 checks pass; the book's -9.00 x 10^16 after A is a printed sign error (both calculators show 9.000000000 16; see notes) |
| 06 | Delta-V - Orbit Simulator | 27-31 (31-35) | 224 | 67 | solution steps 1-5, page 28 (G*M keyed as G × M; see notes) |
| 07 | Equations of Particle Motion | 32-36 (36-40) | 224 | 97 | sample problems, page 33 (16 cases) |
| 08 | Ballistics Trajectory Computations | 37-42 (41-46) | 211 | 97 | sample problem, page 38 (data card page 39; the table printed on the 97, last values from registers on the 67) |
| 09 | Isotope Overlap Corrections | 43-46 (47-50) | 82 | 67 | sample problem, page 44 (Tx/Ty printed on the 97) |
| 10 | Critical Reactor Code | 47-53 (51-57) | 223 | 97 | FAILING: sample problem, page 50: ε, f and PL pass; η, ρ and K do not (the enrichment is not printed; ρ .98 is truncated; see notes) |
| 11 | Semi-Empirical Nuclear Mass Formula | 54-58 (58-62) | 204 | 67 | sample problem, page 55 (the five mass-25 isobars) |
| 12 | Clebsch-Gordon Coefficients and 3j Symbols Evaluation | 59-63 (63-67) | 224 | 97 | sample problems 1-2, page 60 |
| 13 | 32-P Remaining on MM.DDYYYY Given MCI on Earlier MM.DDYYYY | 64-68 (68-72) | 203 | 67 | sample problems 1-2, page 65 (DPM/CPM printed on the 97) |

Titles are as printed on Program Description I (05 "Einsteins", without the
apostrophe of the table of contents; 06 "Delta-V - Orbit Simulator", the table
of contents has DELTA-V--ORBIT SIMULATOR; 12 keeps the book's "Clebsch-Gordon").

## Notes

- Printed output. Where a program prints (-x- / PRINTx: printed on the 97, a
  pause on the 67), the 97 script sets the print switch to MAN and checks the
  printed lines with `print:`; the 67 script is hand-written without them and
  checks the displays. Scripts whose display keys differ (FIX/SCI/ENG, P⇄S, SF,
  →H.MS) are hand-written for each model. Where the book writes a result in
  another format than the program's display, the script sets the display to show
  the book's digits (a display mode only, never a different value).
- 01: SET STATUS ENG 3. Eb(0-λ) is a numerical series ("a minute or more"); the
  scripts `wait:` before going on. Step 153's code is faded and reads like
  36 06; KEY ENTRY RCL8 and the series settle 36 08 (comment on the step).
- 02: four LBL 0 (steps 023, 053, 077, 094), as printed: A-D test flag 3 (a
  number just keyed) and GTO 0 reaches the next LBL 0 below. SCI 4.
- 03: the typed form writes × as "x" (steps 028, 042, 075) and SIN⁻¹ as "asin"
  (046, 059); comments on the steps.
- 04: step 018 is printed "SF 0" with code 35 51 02 (SF 2). The code is kept:
  step 021 tests flag 2 to give the spacelike interval its minus sign, and SF 0
  would switch the program to N = 1 (comment on the step).
- 05: the page 24 solution shows -9.00 x 10^16 after A; A ends with 3 EEX 8 x²
  (positive c²), and the User Instructions (page 25) give 9.000+16. Kept as
  printed (failing), the proof in the script. The last row after step 101 has no
  step number (R/S, 51): transcribed as step 102. The page 25 outputs are
  truncated digits that no display mode shows, so only page 24 is scripted. On
  the 67 each result ends in a PSE/PRTX pause, and the 67 script waits 7 s
  before keying a display change.
- 06: User Instructions step 3 keys G ENTER M × STO 4; the example's M is not
  printed. Storing the footnote's G*M 3.98991E14 directly misses the last
  digits of five results (4.228682E7 for 4.228688E7 ...); M = 3.98991E14 /
  6.6732E-11 = 5.979E24 (derived from the book's two numbers, not printed)
  reproduces every printed digit on both models, and the scripts key that. The
  form writes × as "*", x² as "X**2", COS⁻¹/SIN⁻¹ as "COS-1"/"SIN-1" and F? n as
  "TF n": transcribed in ROM spelling with the printed form in a comment on each
  step. The user stores 3600 in R5, 360 in RD, 180 in RB and G*M in R4 (Note).
- 07: labels 6, 7, 8 and 9 each occur twice, as printed; each GTO searches
  forward and reaches the intended copy (comments on the steps).
- 08: the constants are the book's data card (register printout, page 39),
  keyed in by the scripts. S4 and S6 are printed differently on pages 39 and 41
  (1.316 E-8 / E-3; 9.5697876 E-3 / E-8); kept as in the printout, and the
  example uses only the zones above 1800 ft/s. On the tape 0 and 8 look alike:
  the velocity at 100 yd (2588.) and the time at 200 yd (0.2320) are read as the
  equations on page 39 give them (comment in the script). The book's 2800. and
  165. are DSP 0 displays, so the scripts set DSP 0 first. The 67 script waits
  for the run and checks R4 (2385.) and R5 (0.2320).
- 09: the 67 script checks the next-sample displays and reads Tx, Ty, ΣTx and
  ΣTy from R7, R9, R6 and R8.
- 10: the data card is keyed from the page-49 table (U-235 fuel and graphite
  columns), registers per page 48 and the register table. The enrichment (A) is
  on the card but never printed; the sample says "natural uranium", and the
  scripts key 0.72 % (natural U-235 abundance: NOT from the book). That gives
  η 1.43 and K 1.007 against the book's 1.33 and .936; an enrichment of about
  0.593-0.594 % reproduces both (tried in a scratch copy: all values then pass
  except ρ). The book's ρ .98 is 0.98520 truncated (FIX 2 shows 0.99). Left as
  printed, failing. Step 048 adds N (left in Y by % at 045) to ΣaF rather than
  the fissile term; the book's f .811 matches the program as printed (comment on
  the step). User Instructions step 5 prints STO D for b (register E holds b):
  a Note says so.
- 11: SET STATUS flags 0 and 1 on: the first A or B stores the constants (LBL 9)
  and clears flag 0. The book writes the results in fixed notation; the scripts
  use FIX 2 (SCI 4 would show 1.8069 02 for 180.69).
- 12: printed by an HP-97. D shows the coefficient in SCI 9 and leaves the 3j
  symbol in E.
- 13: problem 1's text says Feb 2, 1977; the solution keys 2.071977 (Feb 7), and
  its 74 days are Feb 7 to Apr 22: the script follows the solution. The book's
  CPM 2.466 x 10^6 is the display 2.4666 06 (its first four digits). The mCi of
  problem 2 shows 2.180919758-08 in FIX 0; the scripts key SCI 2 to show the
  book's 2.18 -08. Steps 149-152 follow a RTN with no label before LBL D and
  never run (there is no LBL 4).

LOOK notes (the KEY ENTRY spelling differs from the ROM's printer mnemonic;
each has a comment on its step and stands as printed):

- 04 step 018: "SF 0" (code SF 2; a printed error, see above).
- 11 step 069: "*" for × (code 71).
- 13 step 064: "STO 6" with code 33 08 (STO 8: the day of month goes to R8, read
  back by step 067; the registers table has R8 = DD); a Note says so.
- 13 step 151: "f GTO c" for code 31 22 13 (GSB C), in the dead steps above.

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p10, 02 p15, 03 p19, 04 p23, 05 p29, 06 p33,
07 p38, 08 p44, 09 p49, 10 p55, 11 p60, 12 p65, 13 p70. Every program draws one card.

- 02, 06, 07, 09, 13: handwritten. 06, 10: no title drawn; the book's program title stands.
- 04: the bars of "γ→|β|" are written ∣ (U+2223), since `|` separates the fields.
- 05: three text lines run over the keys; the cells follow the drawing's two rows (see the comment there).
- 07: boxed keys; the "SOLVE n" (over D) and "RESET" (over E) boxes at the top, beside the title
  "PHYSICS (ANY THREE INPUT)", are not in the f row (comment in the block).
- 08: the drawing prints a second line, "f0=prints  f1=energy and rise", under the title; it is not in the cells.
- 12: START and "→ 3j" are drawn between the two rows and are put in the n row.
- LOOK cell: 09 C f ("1^{st} free. No.": "free." is small, could be "frac.").
