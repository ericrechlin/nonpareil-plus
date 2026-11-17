# Small Business (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-smallbusiness.pdf`, 76 PDF pages,
  SHA-256 `83a96ae44804ab7e6429b505f9a95bfefaab1456da1131011fe0b86d738a2eba`.
- Title as printed (cover): "HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions / Small Business".
- Back cover: "Reorder No. 00097-14039 Printed in U.S.A. 00097-90214" (no date printed).
- Book page N is PDF page N + 4. Table of contents on PDF page 4 (book page ii).

Twelve programs, all on "97 Program Listing" forms (printed tape listings, HP-97 key
codes); the `67/` folder holds the generated twins and the 67 scripts. SET STATUS is not
filled in on most forms; flags 0-3 off, DEG, FIX 2 are recorded where the form is blank.
Scripts with `print:` lines are on the 97 only; each 67 script was written by hand (the 67
shows each PRTX output in a pause, and `wait:` lines let the pauses finish).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Hourly Payroll | 1-10 (5-14) | 165 | 97 | sample problem (employee data card made, written and read back; then a weekly payroll with all 15 printed lines) |
| 02 | Invoicing | 11-14 (15-18) | 108 | 97 | Example 1, page 12 |
| 03 | Account Posting | 15-18 (19-22) | 93 | 97 | sample problem, page 16 (checks follow the program: DSP 0; cents checked in the registers) |
| 04 | Percentages and Proportions with Tabulator | 19-23 (23-27) | 174 | 97 | sample problem, page 20 |
| 05 | Retail Inventory Monitor | 24-27 (28-31) | 65 | 97 | sample problem, page 25 (the book's "115 units" settled as 1115) |
| 06 | Estimating Inventory | 28-33 (32-37) | 139 | 97 | sample problems 1-2, page 30 |
| 07 | Inventory Ordering | 34-37 (38-41) | 83 | 97 | sample problem, page 35 |
| 08 | Order Point Calculation | 38-41 (42-45) | 49 | 97 | sample problem, page 39 |
| 09 | Depreciation Schedules | 42-53 (46-57) | 220 | 97 | Examples 1-2, pages 47-49 |
| 10 | Yearly Amortization Schedule | 54-58 (58-62) | 162 | 97 | sample problem, page 55 |
| 11 | Federal Corporate Income Tax | 59-63 (63-67) | 87 | 97 | sample problems, page 60 |
| 12 | Working Capital Needs - Bardahl Formula | 64-68 (68-72) | 81 | 97 | sample problem, page 66 |

## Notes

- 03: step 006 is `DSP 0` (-63 00) right before the PRTX that prints the register number,
  and the program stays in DSP 0 afterwards. The book's tape and display show two decimals
  (0.00, 6.00, 97.01 ...); the calculator prints and shows 0., 6., 97., 20., 12.; every value
  agrees to the digit shown. The listing is kept as printed (step 006 re-read on the scan by the
  checked: DSP 0; DSP 2 at step 091 is reached only on the invalid-register path), so the
  book's tape must come from another version. Settled: the checks follow what the
  program prints and shows, each with the book's text in a comment, and the cents are checked in
  the registers (DSP 2 RCL 6 = 134.95); a user note says amounts print without cents. The
  invalid-register path (25 A, -1 A) and the W/DATA card are checked too.
- 05: the book's sample prints "115 units" for the quantity sold; the sales are 15 + 100 +
  1000 = 1115 and everything after it (11 units, $1488.45, $162,447.38) needs 1115. The
  script checks 1115.00 (settled).
- 06: kept as printed: steps 010 and 028 call GSB 0 and the printed listing has no LBL 0, so
  A and B (calculate I1 / P with nothing keyed) stop with Error; the examples do not use them.
- 09: step 187: the register digit (KEY ENTRY and KEY CODE) is ambiguous between 6 and 8 in the scan; `RCL 8`
  (FACT/LIFE, stored at step 152) is what makes the crossover example (last year 18, remaining
  life 22, book value 188471.01) come out, so the listing has `RCL 8` with a comment. The crossover
  routine (f D) takes about half a minute of emulated time, hence `wait:` lines in the script.
- 10: the 67 script waits out 15 PRTX pauses.
- 11: kept as printed: B compares with 2500 (four digits, steps 033-036), not 25000; the
  book's own 1975 results (1409.38, 2732.90) are what that gives. The first 1975 result is
  printed "1.409.38" (a stray period).
- 12: duplicated labels A, C and D are intended (forward label search); GTO 9 has no LBL 9 and
  ends in Error for missing data.
- 04: steps 160-161 are struck through by hand in the scan ("superfluous"); transcribed as
  printed with a comment (the step numbers that follow depend on them).
- 01 and 03 write data cards with W/DATA: their scripts use `data: write` / `data: read`.
  01 keys the Standard Married Data Card values into the registers (the book gives them as
  register contents) before making the employee card.

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p10 (p8 is a different card, see below),
02 p17, 03 p21, 04 p25, 05 p30, 06 p35, 07 p40, 08 p44, 09 p54 (p55 is a second, empty card), 10 p60,
11 p65, 12 p71. Every program draws a card; the detector also lists p37 (06) which is not a drawing.

- 01 draws two cards: p8 is the "Standard Weekly Employee Data Card (Married or Single)", a card with
  a title and no labels; p10 is the program's card, handwritten, and is the one transcribed.
- 03, 04: no title is drawn; the book's program title stands ("START WITH R/S" of 03 is put in the f row).
- 04 and 01 are handwritten. 05, 07, 12: names set over two lines are joined.
- 07: the two-line title is joined; the stacked MAD over LT is `\frac{MAD}{LT}`.
- LOOK cells: 01 B n (a diamond with a 1 inside, before DATE), 06 n (a small diamond-with-arrows mark
  before each label, entered as ◇), 07 C f and E (MAD/LT between the lines in C; "START" overprinted by
  MAD in E).
