# Real Estate Investment (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-realestate.pdf`, 72 PDF pages,
  SHA-256 `858b8708e6ff14b5c5cce5ff3f3d9974f666fc919fd0563336c3e7199f0116f4`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / Real Estate Investment".
- Back cover: "Reorder No. 00097-14012 Printed in U.S.A. 00097-90187 Rev. E 5-78".
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. Where the KEY ENTRY as printed differs
from the ROM's mnemonic for the same code, the entry is kept as printed and a
`# ...` comment after the step says why (see the LOOK notes below).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Mortgage Yield | 1-5 (5-9) | 201 | 67 | FAILING: sample problem and chart, page 2, pass except E after 5000 D, C: the book's 10,628.00 / 15,628.00 are 75.92 x 140 = 10628.80 / 15628.80 (printed error, see notes) |
| 02 | Mortgage Pricing No. 1 | 6-10 (10-14) | 200 | 67 | sample problem, page 7 |
| 03 | Mortgage Pricing No. 2 | 11-15 (15-19) | 115 | 67 | sample problem, page 12 |
| 04 | Yearly Amortization Schedule | 16-20 (20-24) | 162 | 97 | sample problem, page 17 (schedule printed on the 97) |
| 05 | Amount of Equity at Any Time | 21-24 (25-28) | 88 | 97 | sample problems (1) and (2), page 22 (printed on the 97) |
| 06 | Ellwood Income Valuation for Income Property Appraisal | 25-28 (29-32) | 95 | 97 | sample problem, page 26 |
| 07 | Income Property Analysis | 29-33 (33-37) | 153 | 67 | sample solution years 1-5, page 30 (incomes printed on the 97) |
| 08 | Return on Equity Rental Property | 34-38 (38-42) | 124 | 97 | FAILING: sample problem, page 35, passes except f C: the book shows 160.00, LBL c stores 160 x 52 = 8320.00 (printed error, see notes) |
| 09 | Real Estate Investment Analysis | 39-47 (43-51) | 222 | 97 | sample problem years 1-3, page 44 (the printed analysis, on the 97) |
| 10 | Internal Rate of Return | 48-54 (52-58) | 166 | 97 | examples 1 and 2, page 51 |
| 11 | Depreciation Schedules | 55-66 (59-70) | 220 | 97 | examples 1 and 2, pages 60-62 |

## Notes

- Printed output. Where a program prints (PRTX on the 97, `-x-` / a pause on
  the 67), the 97 script sets the print switch to MAN and checks the printed
  lines with `print:`; the 67 script has no print lines and checks the displays.
- Long runs: 02 A (about 1 min 20 s, as the book says), 04 f A, 09 D/E, 10
  example 2 D and 11 f D; the scripts `wait:` before checking.
- Key codes printed without a space before a negative code (`16-63`) are
  written `16 -63`: the C loader does not split them (the Python checker does).
- 01: printed error, kept as printed. After 5000 D (75.92 months) and C, E
  shows the balloon, the accumulated payments R1 x PMT and their sum. The book
  prints 10,628.00 and 15,628.00, but any month count displayed 75.92 times 140
  gives 10628.1-10629.5; both calculators show 10628.80 and 15628.80. The chart
  (24 C ... 117.24 R/S, E) passes. A `# Note:` in the listing says so.
- 02: the KEY CODE of step 073 is blank on the form; KEY ENTRY STO + 5, the
  comment "Hold total" and R5 being recalled at step 096 settle 33 61 05
  (comment on the step).
- 03: the book writes "9.5 ÷ 12 STO B"; the script keys 9.5 ENTER 12 ÷ STO B
  (likewise 22.5 and 10.25).
- 04, 05, 06, 09, 10, 11: printer tapes. Faint digits settled from the KEY ENTRY
  (comments on steps): 11 steps 104 (23 09), 112 and 187 (36 08). 06: the
  tape's 6 and 8 look alike in several cells; the passing example settles them.
  06 keys DSP 4 / DSP 0 / DSP 9 to see the book's digits (the form's status is FIX 2).
- 08: printed error, kept as printed: the book shows 160.00 after
  "125 f B 160 f C"; LBL c multiplies the weekly income by 52 ("changes weekly
  income to annual"; output N-INC/ANNUM), so both calculators show 8320.00. The
  other results (and f D, 27.15, printed and unprinted) pass.
  Step 042 is printed X=0? with code 16-34 (X>Y?); the KEY ENTRY and the comment
  ("check if new income input - if no cancel F1") settle X=0? (16 -43), read as
  transposed digits. The example does not tell them apart (R7 is not 0 and
  equals Y): to be decided. In print mode, GTO (i) with I = -222 branches back
  222 steps (forward 2 in the 224-step memory) to skip each PSE, as written.
- 09: page 40 gives an alternative LBL B (steps 026-039) taking the second
  mortgage payment as input; the listing is the one on pages 46-47. The sample
  says years one through five but the tape shows years 1-3; the script runs those.
- 10: label 0 occurs three times (steps 046, 072, 130), as printed; the program
  relies on the forward label search. The last step, 166, is R/S.

LOOK notes (the KEY ENTRY spelling differs from the ROM's printer mnemonic;
each has a comment on its step and stands as printed):

- 01 steps 186, 191; 02 steps 022, 048, 031, 074: Σ+ written "E+" (21),
  RCL Σ+ written "RCL E+" (34 21).
- 03 steps 011, 015, 104; 07 steps 004, 017, 027, 032, 036, 052, 071, 083, 100,
  114: ÷ written "Divide" (81).
- 03 steps 019, 025, 027, 041, 043, 051, 056, 063, 068, 071, 113: P⇄S written
  "f P ex S" (31 42).
- 08 step 111: "RRTX" for PRTX (-14).

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p7, 02 p12, 03 p17, 04 p22, 05 p27, 06 p31,
07 p35, 08 p40, 09 p49, 10 p56, 11 p67 (p68 is a second, empty card). Every program draws a card; the
detector also lists p19 (03) and p37 (07), which are not drawings.

- 05: no title is drawn; the book's program title stands.
- 01, 07, 08: a name set in two lines (PREPAYMENT / YIELD, TAXABLE / INCOME, NEW / INC/WEEK) is joined.
- 03: "f START" is at the title's height; the three lines at the right of E are put in the f and n cells of E.
- 08, 09 are handwritten; 09 has every key in two boxes (upper boxes in the f row).
- LOOK cells: 03 E (three lines under "Yield STO 0", the last cut off), 08 A n ("PY", could be "PV"),
  09 B f (the order of "Value", "bldg life", "RATE", written at angles).
