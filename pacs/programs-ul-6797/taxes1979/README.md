# 1979 Taxes (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-taxes1979.pdf`, 57 PDF pages,
  SHA-256 `e4b4abe85b0e03eadbfa716a6c34f8667cf6ec639f72ebeb14a45ba5549c797a`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / 1979 Taxes".
- Back cover (PDF page 56): "Reorder No. 00097-14004 Printed in U.S.A. 00097-90179 Rev. F 1-80".
  The addendum (PDF page 57) is part number 00097-90252.
- Book page N is PDF page N + 4. Table of contents on PDF page 4.
- Obsolete: this is the 1979 US federal tax law (rates, brackets, forms). The programs are
  transcribed like any other, as a record of the book.

Every listing is a transcription of the printed form, read from the scan; the KEY CODE
column decides what is keyed in. All eight listings are HP-97 printer tape listings
(codes such as `35 -45 01`); the 67 twins are generated. The examples print on the 97
(PRTX); where a 97 script has `print:` lines they check the book's printed lines, and the
67 script (copied without them) checks the steady display only.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | 1979 Alternate Minimum Tax - Joint Returns | 1-6 (5-10) | 181 | 97 | example, page 2 (every printed line; the book's display "42500" after B reads 42500.00 in FIX 2) |
| 01b | Alternate Minimum Tax - Joint Returns (addendum) | addendum (57) | 188 | 97 | addendum solution, PDF page 57 (see notes) |
| 02 | 1979 Maximum Tax - Joint Returns | 7-12 (11-16) | 187 | 97 | example 1, page 8 (Form 4726 lines 3-17, every printed line) |
| 03 | 1979 Single Taxpayers Income Averaging, Tax Table A, Schedule X | 13-20 (17-24) | 221 | 97 | examples 1 and 2, pages 14-15 (all 14 Schedule G lines, tax amount, top bracket rate) |
| 04 | 1979 Married Individuals Income Averaging, Tax Tables B and C, Schedule Y | 21-28 (25-32) | 220 | 97 | examples 1 and 2, pages 22-23 (all Schedule G lines, joint; top bracket rate) |
| 05 | 1979 Head of Household Income Averaging, Tax Table D, Schedule Z | 29-35 (33-39) | 212 | 97 | examples 1 and 2, page 30 (all 14 Schedule G lines, tax amount, top bracket rate) |
| 06 | 1979 New Jobs Credit | 36-39 (40-43) | 32 | 97 | example, page 36 (Form 5884 lines 2c-9) |
| 07 | 1979 Estates and Trusts Tax Rate Schedule, State Death Taxes Credit, Estate and Gift Tax Table | 40-46 (44-50) | 213 | 97 | examples 1 (all twelve table rows with their top bracket rates) and 2, page 41 |
| 08 | 1979 Corporate Tax Rate Schedule | 47-50 (51-54) | 47 | 97 | example, page 47 |

## Notes

- 01: the TOC calls it "Alternative Minimum Tax"; the program page is headed "Alternate".
  The file keeps the page's wording.
- 01 and 01b: the back of the book carries an addendum (PDF page 57): a tax form changed
  after printing, so program 1 needs five edits (insert STO I between steps 013 and 014;
  insert RCL A, RCL I, -, STO A between 107 and 108; delete steps 161 and 165; insert
  X<0?, 0 between 166 and 167 and between 175 and 176) and gives a new solution
  (126.00, 900.00, 20350.00, 12750.00, 7474.00, 14.00). 01 is the listing exactly as
  printed on pages 4-5 and verifies the page 2 example. 01b is not printed in the book:
  it applies those five edits to 01's listing (188 steps) and verifies the addendum's
  solution. The addendum prints "90000 [B]" for the capital gains deduction where page 2
  has "90000 [C]" (B is the itemized deductions: with B the minimum tax comes out 0.00);
  the 01b script keys C, which gives the printed 20350.00, 12750.00 and 7474.00.
  01b may be dropped if only printed listings belong in the library.
- Step 154 of program 1 is printed with a stray dot beside code 55 (scan artefact; the
  code is 55, `%`). Program 5 steps 125-130 read `9 9 STx4 2 STO7 *LBL9` as printed.
- The 97 examples that end in a run of PRTX pauses (02-05) wait for the 67's pauses
  with `wait:` in the script.

## Label cards

This book draws no hand-label card: none of its 57 PDF pages carries a card drawing (`ul_cards.py survey`
finds none, and every page was looked at as a contact sheet: cover, introduction, typed program
descriptions, User Instructions tables, listings, register/status/flag forms, ads, addendum), and its
Assignments boxes are empty. So each program's labels in `labels.cards` are worked out from its User
Instructions table (PDF pages 7, 13, 20, 28, 35, 41, 46, 52; 01b keeps 01's) and checked against the
listing's labels; each block's `page:` and `source:` name the table. A two-line label puts what the key takes
over what it gives ("1979 TI" over "Sched. G"); inputs stored with STO A-E are not labeled. The titles are the
book's program titles. No LOOK cells.
