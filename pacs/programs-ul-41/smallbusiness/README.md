# HP-41 Users' Library Solutions: Small Business

- Manual: `pacs/manuals-ul-41/hp41-ul-smallbusiness-en.pdf`, SHA-256
  `966ca261b54aa703d40fd495ca5c926c23317533b9f47828fbe8aa1e77513f6f` (108 PDF pages, a scan; the text layer is OCR).
- Title as printed: "HEWLETT-PACKARD HP-41 USERS' LIBRARY SOLUTIONS Small Business".
- Part number and date as printed (back cover): 00041-90137 Rev. B 10/80.
- Contents: 10 items, 12 programs. Entry 1 holds two programs (PAYROLL and EMP). The book also prints an 11th, Break-Even
  Analysis (book pages 67-72), which the contents page and the cover list omit (the cover list does name it); it is `11`.
  PDF pages 79-106 are magnetic-card layouts and quick-reference pages, not programs. Book pages are the printed page numbers.

| NN | Program | Book pages (PDF) | Steps | SIZE | Verified by | Status |
|----|---------|------------------|-------|------|-------------|--------|
| 01a | PAYROLL, Payroll | 1-12 (7-18) | 224 | 014+ (020 in the example) | worked examples 1 and 2 (with EMP) | ok, see notes |
| 01b | EMP, Payroll employee data card | 1-12 (7-18) | 129 | 014+ (020 in the example) | worked example 1 up to the card | ok, see notes |
| 02 | INVOICE, Invoicing | 13-17 (19-23) | 74 | 045 | worked example | ok |
| 03 | POST, Account Posting | 18-21 (24-27) | 24 | 025 | worked example | ok |
| 04 | TAB, Tabulator | 22-28 (28-34) | 123 | 6+ (015 in the example) | worked example | ok |
| 05 | RET, Retail Inventory Monitor | 29-33 (35-39) | 85 | 006 | worked example | ok, one printed error |
| 06 | GP and RT, Estimating Inventory | 34-40 (40-46) | 136 | 007 | worked examples 1 and 2 | ok |
| 07 | INVORD, Inventory Ordering | 41-45 (47-51) | 84 | 019 | worked example | ok |
| 08 | ORDPT, Order Point Calculation | 46-50 (52-56) | 38 | 005 | worked example | ok |
| 09 | CAP, Working Capital Needs (Bardahl Formula) | 51-55 (57-61) | 46 | any | worked example | ok |
| 10 | DEP, Depreciation Schedules | 56-66 (62-72) | 233 | 012 | worked example | ok |
| 11 | BEA, Break-Even Analysis | 67-72 (73-78) | 100 | 007 | worked examples 1 and 2 | ok, one known difference |

Entry 6 is one listing with one END: GP is steps 1-92 and RT starts at step 94.

## Notes on the listings

- Every program ends with `.END.` as printed. The wrapped tape lines were joined; a space that the tape leaves at a line
  break is taken from the book's own display of the prompt ("ACCOUNT NO. ?", "% DISC. ?", "SOC SEC NO ?").
  Trailing spaces were counted on the tape ("REG HOURS  ", "O. T. HOURS  ", "PER ENDING  ", all with two spaces).
- The tape numbers steps 01-99 with two digits; the files keep the printed numbers.
- Program 11 is the same listing as Break-Even Analysis in the Business Stat/Marketing/Sales book (`business/08`); it was
  transcribed from this book's own pages first and agrees with that file.
- Programs 01a, 01b, 06 and 10 are longer than a 41CV imports, and 01a, 01b and 10 use the 82143A or card reader: their
  scripts use `model: 41cx`; 01, 03 and 10 name the printer module (`82143a.mod`) for PRA/PRREG/ADV, 01 also `CARD-RDR.MOD`
  (WDTA).

## Notes on the worked examples

- 01: the book keeps each employee on a magnetic card, which a script cannot feed. Both scripts key example 1 (EMP) as
  printed up to the card step; `01a` then stops WDTA and runs PAYROLL (example 2) on the registers EMP left, in place of
  loading the card. The results match the book (G=$258.00, FICA=$15.82, STOCK=$12.90, UW=$1.00, SDED=$87.13, NET=$170.87).
  With the printer module plugged in the 41 sets flag 55, so PAYROLL also asks for the period ending date and prints
  each result instead of stopping at it; those lines are checked on the printout (tape glyphs: `#` for `$` and for the
  digit-group comma, `z` for the sigma). The first name is keyed "BEN A", not "BEN A.": the script runner cannot type a
  period in ALPHA, and the first letter typed after the ALPHA toggle is lost by its key timing, so it is keyed twice.
- 03: only the example's keystrokes up to G.T.=$43.00 (the printout and card write are not run).
- 04: the book's displays carry digit separators (1,356.00), the 41's power-on default, and `FIX 2` is the book's status.
- 06, 07, 08, 09, 10: `FIX 2` is the book's status where the program does not set it.
- 10: with the printer module plugged in the 41 sets flag 55, so the schedules are printed and the book's `[R/S]`
  after each line ("If there is a printer in the system these [R/S] operations won't be necessary") are not needed;
  the script checks the printout.

## Known differences and printed errors

- 05 Retail Inventory Monitor, example: the book prints `C.G.S.=$16,2447.38`, a misplaced comma. The calculator shows
  `C.G.S.=$162,447.38`, which is (150000 + 14050) / 1126 x 1115. The listing is as printed; the script expects the
  calculator's value (printed error in the book's example, not in the listing).
- 11 Break-Even Analysis, example 1: the book prints `UNITS=1920.00`; the calculator shows `UNITS=1,920.00`, because
  the program does not touch flag 29 and the power-on default shows digit separators.
