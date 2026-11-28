# Marketing/Sales (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-marketing.pdf`, 64 PDF pages,
  SHA-256 `bb852f7934767d894e8c713cdf8a4391f48e0ca7ba7bca9ff0d80ae64ffc7ee1`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / Marketing/Sales".
- Back cover: "Reorder No. 00097-14032 Printed in U.S.A. 00097-90207 Revision C 6-78".
- Book page N is PDF page N + 4. Table of contents on PDF page 4 (book page ii).
  PDF pages 60-62 are blank NOTES pages.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. Programs 01 and 02 are on HP-67 forms
(01 typed, 02 hand-written) with HP-67 key codes; 03-10 are HP-97 printer tapes.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Forecasting Using Exponential Smoothing | 1-10 (5-14) | 207 | 67 | FAILING: sample problem, page 6, passes except D1(D): the book prints 106.80, both calculators show 106.68 (printed error, see notes) |
| 02 | Financial Trend Analysis | 11-15 (15-19) | 138 | 67 | sample problem, page 12 |
| 03 | Seasonal Variation Factors (SEAVAR) | 16-19 (20-23) | 83 | 97 | example, page 17 |
| 04 | Price Elasticity of Demand | 20-23 (24-27) | 36 | 97 | sample problem, page 21 |
| 05 | Experience (Learning) Curve for Manufacturing Cost | 24-27 (28-31) | 96 | 97 | FAILING: sample problem, page 25, passes except E: the book prints 620.34, both calculators show 620.36 (see notes) |
| 06 | Breakeven Analysis | 28-31 (32-35) | 77 | 97 | examples 1-2, page 29 |
| 07 | Income Statement (P & L) Analysis | 32-39 (36-43) | 200 | 97 | FAILING: sample problem a)-f), pages 33-35, passes except b) 13.67 (shown 13.66) and f)'s operating expense -2.19 (printed -2.18 on the 97): printed errors, see notes |
| 08 | Internal Rate of Return | 40-46 (44-50) | 166 | 97 | examples 1-2, page 43 |
| 09 | Sales Force Requirements | 47-50 (51-54) | 51 | 97 | sample problem, page 48 |
| 10 | Cost and Price Computations | 51-55 (55-59) | 202 | 97 | sample problems a)-e), page 52 (67 script hand-written: x⇄y is h x⇄y) |

## Notes

- 01: KEY ENTRY uses the form's spellings (`*g LBL f a`, `h Pi`, `h ST I`,
  `f -x-`). Label c occurs twice (steps 025 and 029): f C toggles the print mode
  (the label search runs forward from the current step). The KEY CODE cell of the
  last step (207, h RTN) is blank on the form; 35 22 from KEY ENTRY (comment on
  the step). Printed error: D1(D) after the first B is printed 106.80; page 2's
  equations with X0(D) = 102 and X1(D) = 115 give 106.68, and the book's own
  next output, D1(S) 92.77, is 106.68 / 1.15 (106.80 / 1.15 = 92.87). Kept as
  printed; fails on both. The 97 script checks the two values the program
  prints in non-print mode (MAD on D, sum e_i^2 on E) with `print:`; the 67
  script is hand-written without them.
- 02: hand-written form (`L BL a`, `CL Reg`, `LST X`, `Enter`). Step 071 (RTN)
  is printed with KEY CODE 25 22, not an HP-67 instruction: 35 22 from KEY ENTRY
  and every other RTN. Step 133 (RCL 0) is printed with KEY CODE 00 (the digit
  0): 34 00 from KEY ENTRY (r² is in R0) and the example's sigma_E 0.16 =
  0.44 x sqrt(1 - r²). Both have a comment on the step. Labels B, D, E occur
  more than once (repeated presses step through the results).
- 03: the solution's first line reads "... 6 [A]  R/S  4.00"; A stops at its own
  R/S with 4.00 and a further R/S would run into B with 4 as a 5th quarter, so
  the script does not key it (comment in the script).
- 05: E takes j in X and i in Y; keyed right after C as in the book, j is the
  displayed 424.05 and i is 0, and the program gives C1 x j^k / (1 + k) =
  620.358 (620.36 in FIX 2); the book prints 620.34. Not proved from the book's
  other values, so it is left failing for review. A speck before the 2 at step
  066 (".2") is the digit 2 (code 02), comment on the step.
- 07: the tax rate (.52) is at steps 043-045, 063-065, 111-113 and 189-191 (the
  Program Description's 44-5, 64-5, 112-3, 190-1 are one step later). Steps
  099-103 are marked "superfluous junk" on the form and kept. Printed errors,
  proved from the book's own values: b) 13.67 should be 13.66 (its c) answer
  10634.83 = 7.787 x 10,000 x 13.657%, where 13.67 would give 10645); f)'s
  applied operating expense -2.19 should be -2.18 (32% of 6.8185 = 2.1819; its
  next line 1.64 = 3.82 - 2.18). Both kept as printed; fail. The 97 script
  checks f A's sensitivity table and f B's income statement with `print:`; on
  the 67 each PRTX is a pause and the script waits for the run to end.
- 08: label 0 occurs three times (steps 046, 072, 130), as printed. Example 2 has
  24 cash flows, so the largest (35,000) is keyed with B first. The runs take
  minutes of calculator time; the script `wait:`s before checking.
- 09: label E occurs three times (total customers, total calls, salesmen N).

No LOOK notes: every KEY ENTRY matches the ROM's printer mnemonic for its code.

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 12, 02 p. 17, 03 p. 22, 04 p. 26, 05 p. 30, 06 p. 34, 07 p. 40,
08 p. 48, 09 p. 53, 10 p. 57. All are typed.

- The detector's second drawing for 06 (PDF page 34, lower) is the same card's edge, not a second card. 07 draws
  a second card on PDF page 41: blank (no title, no labels), not a block of its own.
- Programs 03, 04, 07 and 10 draw no title; the book's program title is used.
- 05: C_1 is printed higher than the other labels and is put in the n row with them. 09: the labels are printed
  left of their tabs and are put in key order A-E (P, C_i, F_i, ΣC_iF_i, N).
- 07's f labels are drawn on two or three lines ("Net" / "Sale" / "($)" is written as one label).
- LOOK cells: 01 (the typewriter alpha of the first n label and the sigma-like symbol of the last, read as α and
  Σ); 06 (the five n labels each start with a diamond-and-arrows glyph, written ◇).
- Every program has a drawing.
