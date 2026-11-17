# HP-41 Users' Library Solutions: 1979 Taxes

- Manual: `pacs/manuals-ul-41/hp41-ul-taxes1979-en.pdf`
- SHA-256: `8ecd000003c206677b52d25d771a847b447e5e79ff8d143c089bc50ae554a22e`
- Title: HP-41C Users' Library Solutions: 1979 Taxes. Part number as printed on the back cover:
  00041-90222 (no date printed).
- Book page n is PDF page n + 4.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Alternative Minimum Tax, Joint Returns | 1-5 | 180 (printed numbering ends at 179) | 013 | script (41cx: 326 bytes) | known difference (below) |
| 02 | Maximum Tax, Joint Returns | 7-11 | 187 | 016 | script (example 1) | ok |
| 03 | Single Taxpayers Income Averaging, Tax Table A, Schedule X | 13-19 | 250 | 016 | script (examples 1, 2) | ok |
| 04 | Married Individuals Income Averaging, Tax Tables B and C, Schedule Y | 21-27 | 277 | 015 | script (examples 1, 2) | ok |
| 05 | Head of Household Income Averaging, Tax Table D, Schedule Z | 29-36 | 251 | 016 | script (examples 1, 2) | ok |
| 06 | New Jobs Credit | 37-39 | 49 | 003 | script | ok |
| 07 | Estates and Trusts, State Death Tax Credit, Estate and Gift Tax | 41-46 | 220 | 005 | script (both examples and all rows of the book's example table) | ok |
| 08 | Corporate Tax Rate Schedule | 48-50 | 50 | 005 | script | ok |

All programs have a worked example, so none is formula-settled. Programs over about 310 bytes use
`model: 41cx` in their scripts. The rate tables are program steps (bracket and rate increments),
transcribed as printed; the examples reproduce the book's results.

## Known differences and printed errors

- 01 Alternative Minimum Tax, example (page 2): the book shows L=$900.00, TOT T=$20,350.00 and
  AMT=$7,474.00. The listing is transcribed as printed (steps 98-101: RCL 09, RCL 10, 0, STO 09;
  checked at 200 dpi), and the calculator shows L=$0.00, TOT T=$20,125.00 and AMT=$7,249.00 (the
  difference, 225, is 25% of 900). The book's values need R09 to hold 900 at step 111; the printed
  steps clear it. The script expects what the calculator shows; income tax (IT), MT and TBR agree
  with the book.
- 01: the tape prints step number 152 twice (AVIEW, then "TTPI ?"), so the printed numbers after it
  are one lower than the real step count and the printed END is 179. The steps are as printed; the
  listing is numbered by true position (180 with END). Step 71 is printed with a label diamond
  before ST* (a print artifact); it is listed as `ST* 04`.
- Prompts longer than 12 characters show their last 12 (script `=>` checks follow that).
