# Pulmonary (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-pulmonary.pdf`, 80 PDF pages,
  SHA-256 `ab13fc3e286a4a96cc095fea27748a7499a457bf926cf216323575297655a3fd`.
- Title as printed (cover): "HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions / Pulmonary".
- Back cover: "Reorder No. 00097-14037 Printed in U.S.A. 00097-90212 Revision B 3-78".
- Book page N is PDF page N + 6. Table of contents on PDF pages 4-5 (book pages ii-iii).

Fourteen programs. The table of contents also lists "Pulmonary Program Series" (book
pages 11-12, not a program): a Respiratory Intensive Care Example that runs the programs
in sequence; where a program alone, with the values the series carries over keyed in as
printed, reproduces one of its values, that program's script checks it too. Every listing
is a printed HP-97 tape on a "97 Program Listing" form (SET STATUS: flags 0-3 off, DEG,
FIX 2); the scripts are hand-written for each model (`print:` lines, checking the PRTX
output, are on the 97 only).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Pulmonary Medicine/Male Spirometry Standards | 1-5 (7-11) | 203 | 97 | sample problem, page 2 |
| 02 | Pulmonary Medicine/Female Spirometry Standards | 6-10 (12-16) | 219 | 97 | sample problem, page 7 (height and age stored by program 01, `load:`) |
| 03 | Lung Diffusion | 13-16 (19-22) | 51 | 97 | sample problems 1-2, page 14 |
| 04 | Water Vapor Pressure and Respiratory Gas Conversions | 17-22 (23-28) | 145 | 97 | sample problems 1-2, page 19 |
| 05 | Ventilator Setup and Corrections (Radford) | 23-29 (29-35) | 176 | 97 | sample problems 1-2, page 25 |
| 06 | Arterial CO2 Normalization | 30-33 (36-39) | 51 | 97 | sample problem, page 31 |
| 07 | Blood Acid-Base Status | 34-38 (40-44) | 94 | 97 | sample problem, page 36; series, page 11 (venous TCO2 and BE, arterial BE) |
| 08 | Virtual PO2 and O2 Saturation and Content | 39-45 (45-51) | 172 | 97 | sample problems 1-2, page 42; series, pages 11-12 (venous, arterial, alveolar) |
| 09 | Anaerobic PCO2 and pH Change | 46-49 (52-55) | 82 | 97 | sample problem, page 47; series, page 11 (venous, arterial) |
| 10 | Anaerobic PO2 Change | 50-53 (56-59) | 91 | 97 | sample problem, page 51; series, page 11 (venous, arterial) |
| 11 | Dead Space Fraction | 54-58 (60-64) | 89 | 97 | sample problem, page 55 (all three ways) |
| 12 | Alveolar-Arterial Oxygen Tension Difference | 59-62 (65-68) | 82 | 97 | sample problem, page 60; series, page 12 |
| 13 | Physiologic Shunt and Fick | 63-66 (69-72) | 51 | 97 | sample problem, page 64; series, page 12 (CO only) |
| 14 | Body Surface Area for Cardio Pulmonary Programs | 67-71 (73-77) | 118 | 97 | sample problems 1-2, page 68; series, page 12 |

## Notes

- 01: Program Description I (page 1) prints VC = (0.58·Ht)-...; the listing keys .058,
  which the example confirms (a `#` comment in the listing).
- 02: the female card has no A or f A; the book's solution stores height and age with the
  male card (program 01) and then reads the female card. The script does the same with
  `load:` (registers kept); `# Note:` lines in the listing say so.
- 05: kept as printed, with `# Note:` lines: for a female of 23 kg or less, D's GTO 2
  (step 068) looks meant for the male curve at LBL 2 (step 023), but the label search
  from step 068 finds the altitude routine's LBL 2 (step 129) first, so D gives no tidal
  volume (shown 0.00 from a fresh start for `20 A 0 B 15 C D`; the male case gives 172.10).
  The book's example (a 170 lb male) is not affected. The labels table on page 29 puts
  ACTIVE under d; the card strip, User Instructions and listing comments have f C =
  activity, f D = tracheotomy.
- 04 (LBL 0 at 012 and 137) and 11 (LBL 0 at 013, 023, 084) reuse labels and rely on the
  forward label search; both examples run those paths. 11's steps 078-083 divide by zero
  on purpose ("Error" when neither VCO2 nor VO2 was entered).
- 07: the series' arterial TCO2 (25.18) is not checked: run alone, D shows 25.17; in the
  series R6 also holds the BT that program 08 stores (R6 = 1000 pH + BT/1000), so 07 sees
  pH 7.400039. The arterial BE (-0.04) is checked.
- 08 and 14 are step-for-step the same as Cardiac programs 01 and 02.
- 09: page 11 prints the venous PCO2 as "48Ø2" with a hand-set point; read as 48.02, which
  the program gives. The Detailed User Instructions on page 48 describe the PO2 program.
- 10: the Detailed User Instructions on page 52 are crossed out in the scan (text from the
  PCO2 program).
- 11 and 13 series values not checked: they need the unrounded values the earlier programs
  leave in memory. Keyed as printed, 11's alveolar ventilation is 4.75 (book 4.74) and 13's
  shunt is 11.81% (book 11.85%); 13's CO 4.96 is checked.

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p9, 02 p14, 03 p21, 04 p26, 05 p32 (p33 is a
second, empty card), 06 p38, 07 p43, 08 p49, 09 p54, 10 p58, 11 p62 (again p63), 12 p67, 13 p71, 14 p75.
Every program draws a card. The detector also lists p77 for 14: a program listing, not a drawing.

- Many keys carry two lines of one size. Where the lines are two quantities (01, 02, 05, 08) the upper is
  put in the f row and the lower in the n row; where they are one name over two lines (09, 10) they are
  joined in the n row.
- 04, 07, 11: subscripts and the stacked V_D over V_T are as drawn (`_{}`, `\dot{}`, `\frac{}{}`).
- 02: "FEV." is drawn so (no subscript). 09: the H of "pH" in the title is raised in the drawing.
- LOOK cells: 03 D n ("t_{BH}": H overstruck), 12 A n (subscript of the first P: I, l or 1).
