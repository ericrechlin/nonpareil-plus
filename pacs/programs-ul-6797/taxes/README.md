# Taxes (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-taxes.pdf`, 84 PDF pages,
  SHA-256 `c2dd9c69bda4c50da1e42efe3d4253d839e8f43325633c83e2fe44bf5dab5ee9`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / Taxes".
- Back cover: "Reorder No. 00097-14004 Printed in U.S.A. 00097-90179 Revision C 2-78".
- Book page N is PDF page N + 6. The table of contents is on PDF page 4 (the
  contents page lists twelve programs, the last three on its second half).
- Tax law: every program uses the 1977 federal rates and forms (Schedules X, Y, Z,
  Tax Tables A-C, Form 4726, Schedule G, 1977 estate and gift rates). That law is
  long obsolete; the programs are transcribed as printed.

Every listing is a transcription of a "97 Program Listing" form (HP-97 key codes,
printer mnemonics in the KEY ENTRY column), so the listings are in `97/`; the
`67/` listings are generated twins. Every SET STATUS is flags 0-3 off, DEG, FIX 2
(program 12's listing leaves the display at the program's own DSP settings).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Income Tax Planning - I | 1-8 (7-14) | 205 | 97 | sample problem, page 3 (the three taxes), with tax table card 2 (married-joint, page 5) keyed in at the card prompt |
| 02 | Federal Income Tax - Single, Tax Table A | 9-13 (15-19) | 186 | 97 | sample problem a)-f), page 10 (tax and top rate; f) is the all-9s overflow) |
| 03 | Federal Income Tax - Joint or Separate, Tax Tables B and C | 14-18 (20-24) | 215 | 97 | FAILING: sample problem, page 15: 30 of 31 checks pass; joint case d) tax is 7,924.00 on the calculator, 7,926.00 in the book (see notes) |
| 04 | Federal Income Tax - Single (Schedule X) | 19-24 (25-30) | 218 | 97 | FAILING: sample problem a)-l), page 21: 22 of 23 pass; case a) printed 113.34 is 113.35 (printed error, see notes); also checked against Schedule X for 541 incomes |
| 05 | Federal Income Tax - Joint or Separate (Schedule Y) | 25-30 (31-36) | 223 | 97 | sample problem a)-l), page 27; also checked against the rate schedule for 541 incomes |
| 06 | Schedule TC Tax Computation Schedule Form 1040 | 31-35 (37-41) | 140 | 97 | sample problems, page 32 (single and married filing separately; the 97 checks the printed tape, the 67 the last line) |
| 07 | Tax Deduction Schedule A Form 1040 Medical and Dental | 36-40 (42-46) | 92 | 97 | sample problems 1 and 2, pages 37-38 (the 97 checks the printed tape) |
| 08 | Maximum Tax on Earned Income - 1977 and After | 41-50 (47-56) | 219 | 97 | FAILING: problems 1a-d, 2, 3 (the printed tape) pass; problem 4 (earned income 10,000, "all 9s") shows Error (see notes) |
| 09 | Income Averaging Tax - 1977 and Later | 51-58 (57-64) | 224 | 97 | sample problems 1d, 2c, 3 (the Schedule G tape), 4, then 1a, 1b, 1c, pages 53-55 |
| 10 | Federal Estate/Gift Tax - 1977 and Later | 59-63 (65-69) | 224 | 97 | sample problem a)-j), page 60 (handwritten solutions) |
| 11 | Federal Estate Tax Credit for State Taxes Paid | 64-68 (70-74) | 159 | 97 | sample problem a)-g), page 65 (handwritten solutions) |
| 12 | Estate/Gift Tax Portfolio Valuation | 69-74 (75-80) | 110 | 97 | sample problem, pages 70 and 72 (three securities, accumulated total, item count) |

## Notes

- 01 reads its tax tables from data cards (six cards on page 5, recorded as
  `# Data card` lines). As in Home Management 01, the harness has no cards: the
  script stops the MERGE/PAUSE loop, keys card 2's registers in (R0-R9, S0-S3
  through P/S) and resumes with 2 R/S. E runs for 30-45 s on the book's
  calculator; the 97 script waits 60 s. The label table on page 8 is from an
  earlier version of the program (E at 102, 2 at 045, 9 at 058; the printed steps
  put them at 106, 048, 065).
- 02-05 and 11: several LBL 0/1/2 appear more than once (the forms' label tables
  call them SKIP); kept as printed. The first label is the one the ROM finds.
- 02, 03: "A shows 750" means DSP 0 shows `750.`; the book writes 750.00. Case f)
  of 02 and the "out of limits" case of 03 show all 9s (`9.999999999 99`, the
  overflow from N!).
- 03: printed value that the listing does not give: case d) (joint, 37,528, five
  exemptions) is 7,926.00 in the book; the listing as printed gives 7,924.00
  (rate 39 passes). The tax in this bracket moves by exactly 78 per 200 of income
  (39%), so this is not a slip in the listing's arithmetic; the book's value is
  kept in the script. To settle (print or tax-table rounding of the
  book's own example).
- 04: case a) is printed 113.34. Schedule X on page 20 gives 70 + 15% of
  (2,989 - 2,700) = 113.35, which the calculator shows. Printed error, kept.
  Step 037 reads 0 (the first digit of the "90" bracket test); a first reading
  of 6 was corrected after a high-resolution look at the scan and the program's
  own logic (GTO 2 after "90").
- 06 and 07 print their line items (PRINT x). The 97 scripts check the printed
  tape; the 67 scripts wait through the 5 s pauses and check only the last
  value. 07's program ends with the line counter 10.00 in the display.
- 08: the entries (1.00, 2.00, 3.00 flashing) are keyed in a pause; the scripts
  stop each pause (`stop:`) and resume with R/S as in 01. Problem 4's "all 9s"
  (overflow) is the book's behavior for "maximum tax not applicable"; the listing
  has `X<0? LN` (step 113-114), which gives Error on the emulated 67 and 97 for
  a negative earned taxable income, not all 9s. Left failing with the book's value.
- 09: steps 001 and 005 are both printed LBL e; only the first is reachable
  (f e sets the print option). The example of page 54 is run from power-on in
  the order the book gives (1d, 2c, 3, 4); 1a-1c follow. Page 54 prints
  "1,380" for the tax and rate of 2c where the tape shows 0.22: 1380.22 is keyed.
  The tape line 18 reads 1,443.80 (faint 8).
- 10, 11: the sample problems and solutions are handwritten; the scripts use
  those values (all pass). 11 is not in the first contents listing but is on the
  back cover list and pages 64-68.
- 12: both LBL C labels carry code 21 13, so "C c" (print off) has no label to
  run; kept as printed. Shares are keyed in a stopped pause (`stop:`, digits,
  R/S) because the first key of a quick entry ends the pause in the emulator.
  Listing II is blank (110 steps).

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p10, 02 p17, 03 p22, 04 p28, 05 p34, 06 p39,
07 p45, 08 p54, 09 p62, 10 p67, 11 p72, 12 p77. Every program draws a card.

- 01 draws a second card (p11, "TAX TABLE CARD 1 (or 2)": three dollar-range lines, no labels); 12 draws a
  second card (p78, handwritten "Keystroke Sequence for Sample Problem", no labels). The detector also lists
  p80 for 12: a program listing, not a drawing. The first card of each is transcribed.
- 02, 03: the two-line titles are joined. 05: three-line names are joined.
- 10, 11, 12 are handwritten; 12 has every key boxed (upper box f). The "n↑" written beside 12's title
  and "(Form 1040) (Sched. D,G)" beside 01's are not in the cells (comments in the blocks).
- No LOOK cells.
