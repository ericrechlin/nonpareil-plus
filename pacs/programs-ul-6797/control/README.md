# Control Systems (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-control.pdf`, 60 PDF pages,
  SHA-256 `93e87d0ae1f2effdaf28e0a2df6f22e7134d784f3596dc7eb32305ca1ef92a23`.
- Title as printed (cover): "HEWLETT-PACKARD / HP-67 HP-97 / Users' Library Solutions / Control Systems".
- Back cover: "Reorder No. 00097-14026 Printed in U.S.A. 00097-90201 Revision B 11-77".
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. Programs 01-05 and 07-12 are printed
tape listings ("97 Program Listing", HP-97 codes); 06 is a hand-written
"67 Program Listing" with HP-67 codes.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Frequency Response of a Transfer Function | 1-4 (5-8) | 80 | 97 | sample problem, page 2 (ω = .01, .1, 1, 10) |
| 02 | Bode of Transfer Function That Has Each Pole and Zero Given | 5-8 (9-12) | 77 | 97 | sample problem, page 6 |
| 03 | Bode of Second-Order over Third-Order Transfer Function | 9-13 (13-17) | 82 | 97 | sample problem, page 10, with option 3 keyed into the program (see notes) |
| 04 | Bode of Second-Order over Second-Order Times S**N Transfer Function | 14-18 (18-22) | 81 | 97 | sample problem, page 15, with option 3 keyed into the program (see notes) |
| 05 | Pole-Zero to Group Delay | 19-22 (23-26) | 44 | 97 | sample problem, page 20 (poles keyed into the program; 16 delays) |
| 06 | Routh Test for Continuous and Discrete Time System Stability | 23-27 (27-31) | 224 | 67 | sample problems 1)-3), page 24 (see notes) |
| 07 | Convert Frequency Response, Open Loop, Closed Loop | 28-31 (32-35) | 64 | 97 | sample problem, page 29 |
| 08 | Aid to Root Locus Plots I - Real Poles | 32-35 (36-39) | 74 | 97 | FAILING: sample problem, page 33: i) and iii) pass; ii) K shows 519.60, the book prints 519.61 (φ and ω as printed) |
| 09 | Aid to Root Locus Plots II - Complex Poles | 36-39 (40-43) | 87 | 97 | FAILING: sample problem, page 37: (1) and (2) pass; (3) after the book's 8 iterations shows φ 180.05, ω 5.01, K 657.3 (book 180.01, 5.00, 656.3) |
| 10 | Classical Control Gains | 40-44 (44-48) | 79 | 97 | sample problems 1-2, page 42 |
| 11 | First Order Regulator | 45-48 (49-52) | 51 | 97 | sample problems 1-4, page 46 |
| 12 | Second Order Regulator | 49-52 (53-56) | 95 | 97 | sample problems 1-3, page 50 |

## Notes

- 03, 04: the sample problems use option 3 (s³ in the numerator), which edits
  the program in W/PRGM. The scripts do it with the W/PRGM switch (`switch: 2 0`
  on the 97, `switch: 1 0` on the 67, so the 67 scripts are hand-written) and
  check the step display. 03: GTO 1, DEL (the LBL 1 at step 026), RCL 8, -
  (page 12). 04: GTO 1, then RCL 8, x², - after the LBL 1 at step 055 (page 17).
  04's solution on page 15 writes "[g][DEL][g][DEL][RCL]8[√‾][x²][-]", HP-65
  keystrokes; the 67/97 program has nothing to delete there, so the script
  follows page 17.
- 05: the poles are keyed into the program after the LBL 0 at step 001 (W/PRGM,
  hand-written 67 script for the switch); the book's ".787 OC" is .787 ENTER 0 C.
- 06: the listing is HP-67 (hand-written form). Step 162 is printed with KEY
  CODE 35 33 (h ST I) and KEY ENTRY R↓; the entry and the logic (LBL 6 swaps I
  and D around RCL (i), and only R↓ restores I) settle it as 35 53 (comment on
  the step). f e (READ) takes each coefficient in a PAUSE loop; on the emulator
  only the first key of a coefficient lands in a pause, so problem 1 (one-digit
  coefficients) is keyed in the pauses and problems 2 and 3 store the
  coefficients in R0-R4 and n in E, where steps 198-204 put them. The 97 script
  checks E's printed polynomial (`print:`, MAN); the 67 script is hand-written
  and waits for the PRINTX pauses to end. Labels a, d and e each occur twice, as
  printed (the label search runs forward).
- 08, 09: B runs about 5 s, so each `C B` iteration is followed by `wait: 10`.
  The scripts check only the final φ, ω and K the book gives. 09's problem
  (3) reaches φ = 180.01 after 11 iterations, at ω = 5.00 (5.0017), K = 656.2;
  the exact root is ω = 5, K = 656, so the book's values look like an
  extrapolated or differently iterated result (the description allows mental
  extrapolation); not settled here. 08 iii): the solution writes "σ = -25", the
  problem statement -2.5 (the script uses -2.5). 09's description writes
  ω2 = ω1(4 - φ/180); the listing (and 08's description) divide by 60.
- 08, 09: x≷y is keyed h 7 on the 67 (hand-written 67 scripts).

LOOK notes (the KEY ENTRY spelling differs from the ROM's printer mnemonic):

- 06 step 173: "W/DATA" (ROM WDTA), kept as printed with a comment on the step.
