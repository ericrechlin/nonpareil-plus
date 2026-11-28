# Earth Sciences (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-earth.pdf`, 80 PDF pages,
  SHA-256 `bd51caa0f29263865b460fbe960da41826b6bd6a4a1c1b4e96030f39dc7b9448`.
- Title as printed (cover): "HEWLETT-PACKARD HP-67 HP-97 Users' Library Solutions / Earth Sciences".
- Back cover (PDF page 80): "Reorder No. 00097-14017 Printed in U.S.A. 00097-90192 Revision B 2-78".
- Book page N is PDF page N + 6. Table of contents on PDF pages 4-5.

Fifteen programs. 01-14 are "97 Program Listing" forms carrying an HP-97 printer tape (listings in
`97/`, `67/` twins generated); 15 is a hand-written "67 Program Listing" with HP-67 key codes (listing
in `67/`, `97/` twin generated). Every program fits on one card (13, 14 and 15 use both sides).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Earthquake Magnitude - Energy Conversion | 1-4 (7-10) | 92 | 97 | solutions 1-2, page 2 |
| 02 | P and S Seismic Wave Velocity Determination | 5-8 (11-14) | 73 | 97 | solution 1)-3), page 6 |
| 03 | Electromagnetic Seismograph Frequency Response | 9-12 (15-18) | 86 | 97 | solution, page 10 (the three results) |
| 04 | Earthquake Seismic Wave Radiation Pattern: Shear Fault | 13-16 (19-22) | 85 | 97 | solution, page 14 |
| 05 | Plate - Tectonic Velocities | 17-20 (23-26) | 83 | 97 | solutions 1-2, page 18 |
| 06 | Plunge and Rake of Faults | 21-24 (27-30) | 72 | 97 | solution, page 22 |
| 07 | Depth of Strata | 25-28 (31-34) | 96 | 97 | solution, page 26 (D only; see notes on E) |
| 08 | Strata Thickness | 29-33 (35-39) | 110 | 97 | solutions 1-3, page 30 (two keyed values settled, see notes) |
| 09 | True and Apparent Dips | 34-37 (40-43) | 78 | 97 | solutions 1-2, page 35 |
| 10 | Bouguer Anomoly Gravity Reduction | 38-41 (44-47) | 82 | 97 | solution, page 39 |
| 11 | Geocentric Distance - Azimuth - Back Azimuth | 42-45 (48-51) | 100 | 97 | solutions (1)-(3), page 43 |
| 12 | Heat Flow | 46-52 (52-58) | 115 | 97 | solutions 1, 2a, 2b, pages 48-49 |
| 13 | Physical Properties of Seawater | 53-57 (59-63) | 194 | 97 | solution, page 54 (97 also checks the printed lines) |
| 14 | Sigma-T and AOU | 58-62 (64-68) | 223 | 97 | solution, page 59 (data card keyed; 97 also checks the printed lines) |
| 15 | Atmospheric Thermodynamics | 63-71 (69-77) | 223 | 67 | sample problem, page 64 (data card keyed) |

## Notes

- **Titles.** 04 is "Earthquake Seismic Wave Radiation Pattern: Shear Fault" (the file name has " - "
  for the colon). 10 is spelled "Anomoly" in the table of contents and on the Program Description
  (the back cover's list spells "Anomaly"). 12 is "Heat Flow" in the table of contents and "Heat Flow
  - Geophysics" on the Program Description.
- **Printed results and waits.** Most programs show results with PRTX, which is a 5 s pause on the
  HP-67. The scripts wait after these results (and after the keys that start a run) so that each
  run has stopped before the next keys. 13 and 14 set the 97's print switch to MAN and check the
  printed lines with `print:`; their 67 scripts are hand-written without `print:`.
- **Display formats keyed.** 02 (FIX 5), 13 and 14 (FIX 4) and 15 (FIX 3) do not set their display
  format in the program, so the scripts key it first; the other model's script is hand-written for
  those (`f DSP DSP n` on the 67, `FIX DSP n` on the 97), and for 05 (CL REG: f 2 / f EEX; R↓: R↓ / h 8).
- **SCI exponents.** 13: the book writes 5.9035-03 and 7.3533-02; the display shows a blank before
  the exponent (`5.9035 -03`), which the script expects (comment in the script).
- **01.** The Richter, Hodgson and Gordon energies (SCI 9) and the conversions to B.T.U., ft-lbs and
  joules all pass as printed.
- **03.** The solution gives only the three results (A ratio -41.12 db, phase -133.95 deg, A ratio
  at 5 Hz -32.29 db); the keystrokes are those of the User Instructions.
- **07.** Step 095 is printed GTO D (22 14) in both columns and kept as printed. E (d5, "dip and
  slope in same direction, S not at right angles") therefore jumps back into D, which stores the
  stack over R1-R4; E does not give d5 = S (tan d cos s sin a - sin s) of page 25 (GTO 2 would, as
  D's LBL 2 with flag 1 clear gives the minus sign). The book's example uses D only, which passes.
  A `# Note:` in the listing says so. Reported.
- **08.** Two solution lines key a value that does not match the problem or the answer: problem 1
  keys "20" for a breadth of 200 m (the answer 20.04 is 200 sin 5 deg 45'; 20 would give 2.00) and
  problem 3 keys "428" for a traverse of 4281 ft (the answer 359.46 is 4281 (sin 20 cos 5.25
  sin 29.933 - sin 5.25 cos 20); 428 would give 35.94). The scripts key 200 and 4281, with the
  reasoning in comments; the book's results are unchanged. Step 031 (*LBL B) is faint on the tape;
  the code 21 12 settles it.
- **10.** Step 052's code is faint (reads like 03); KEY ENTRY 0 and the constant .0000059 settle 00.
- **11.** Delta for problem (1) is shown in DSP 9 (0.000999995) as the book does (DSP 9 keyed, then
  DSP 2 for Zo and Z).
- **14.** Step 034's sign is faint (reads like ÷); the code -55 and the polynomial settle +. The
  constants (User Instructions step 1, page 60) are recorded as a data card in the listing and keyed
  by the scripts (R0-R9, I; S0-S9 through P⇄S).
- **15.** A hand-written HP-67 form. Its data card (book page 71: R0-R7, S0-S9) is recorded in the
  listing and keyed by the scripts. Code cells settled from the KEY ENTRY column, each with a comment
  on its step: 010, 068, 172 printed "25 22" for h RTN (35 22); 146 printed with an overwritten last
  digit (reads like 34 06) for RCL 5 (34 05, which the T_LCL formula needs and the example confirms);
  216 printed "21 25 00" for f LBL 0 (31 25 00); 135 is written "g LBL A" with code 31 25 11 (f LBL A).
  The form writes P⇄S as "PS", transcribed f P⇄S. The Tw iteration (f a, R/S) runs about 30 s.

LOOK notes (the KEY ENTRY as printed differs from the ROM's mnemonic; each has a comment on its step
and stands as printed):

- 15 step 060: "h yx" with code 35 62 (h 1/x); the formula Td = R1 / ln(...) - R0 needs 1/x and the
  example passes.

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 9, 02 p. 13, 03 p. 17, 04 p. 21, 05 p. 25, 06 p. 29, 07 p. 33,
08 p. 37, 09 p. 42, 10 p. 46, 11 p. 50, 12 p. 56, 13 p. 61, 14 p. 66, 15 p. 71. Programs 13-15 are drawn by
hand; the rest are typed.

- Program 08 draws a second card on PDF page 38: blank (no title, no labels), so it is not a block of its own.
- Programs 12 and 13 and 14 and 15 carry LOOK cells: 12 the stray "Q" under "Total Temp"; 13 the unit letters
  of the third f label; 14 the second symbol of the fourth n label (g or θ); 15 the character after "p" in the
  fourth f label.
- Every program has a drawing.
