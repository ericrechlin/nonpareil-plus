# HP-67/97 Users' Library Solutions: Test Statistics

- Manual: `pacs/manuals-ul-6797/hp6797-ul-teststat.pdf` (60 PDF pages)
- SHA-256: `a0bb771a149c8943579e6c97ecac0d47e897076e5975d33446b011b59273ce94`
- Title (cover): "HP-67/HP-97 Users' Library Solutions: Test Statistics"
- Part number and date (back cover, PDF page 60): "Reorder No. 00097-14008 Printed in U.S.A. 00097-90183 Revision B 12-77"
- Book page N is PDF page N + 4. The table of contents is on PDF page 4.

Every listing is a "97 Program Listing I" form carrying an HP-97 printer tape:
the KEY ENTRY column is the printer's mnemonic, so the listings are in `97/`
and the `67/` listings are generated twins. Every SET STATUS is flags 0-3 off,
DEG, FIX 2, the power-on state. Each program fits on one card side.

| NN | Title | Book pages | Steps | Model | Verification |
|----|-------|-----------|-------|-------|--------------|
| 01 | One Sample Test Statistics for the Mean | 1-4 | 80 | 97 | example, page 2 |
| 02 | Test Statistics for the Correlation Coefficient | 5-8 | 58 | 97 | example, page 6 |
| 03 | Differences Among Proportions | 9-12 | 56 | 97 | example, page 10 |
| 04 | Behrens-Fisher Statistic | 13-16 | 89 | 97 | example, page 14 (theta in DEG) |
| 05 | Kruskal-Wallis Statistic | 17-22 | 55 | 97 | example, page 19 |
| 06 | Mean-Square Successive Difference | 23-26 | 55 | 97 | example, page 24 |
| 07 | The Run Test for Randomness | 27-31 | 49 | 97 | example, page 29 |
| 08 | Intraclass Correlation Coefficient | 32-36 | 77 | 97 | example, page 34 (T3-T7 are not printed, not checked) |
| 09 | Fisher's Exact Test for a 2 x 2 Contingency Table | 37-41 | 75 | 97 | example, page 39 |
| 10 | Bartlett's Chi-Square Statistic | 42-45 | 72 | 97 | example, page 43 |
| 11 | Mann-Whitney Statistic | 46-49 | 54 | 97 | example, page 47 |
| 12 | Kendall's Coefficient of Concordance | 50-53 | 67 | 97 | example, page 51 |

Notes:

- 02: steps 008 and 016 `GTO 9` have no `LBL 9`; it is the program's deliberate
  error stop for |r| >= 1, |rho0| >= 1 or n <= 3 (Remark 1, "flashing zeros").
- 05: the book prints two User Instructions pages. Page 20 deletes an erroneous
  rank with `f B` (LBL b in the listing); page 21 says `GTO 1 R/S`, which the
  listing has no LBL 1 for. The example does not use either.
- 08, 12: the examples start with `f CL REG`, which is `f 2` on the HP-97 and
  `f EEX` on the HP-67, so the `67/` scripts of these two are hand-written.
- 09: the step number 058 is faint on the tape (its 8 reads like a 9); the
  steps run in sequence and the program runs the example.

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p7, 02 p11, 03 p15, 04 p19, 05 p24, 06 p29,
07 p34, 08 p39, 09 p44, 10 p48, 11 p52, 12 p56. Every program draws a card.

- 02, 03, 06, 07, 08 (and 09, whose detected box is only the instructions table) draw a small card picture
  at the top of the User Instructions page that the page detector misses; they were found by looking at
  the pages. The detector also lists p25 for 05, an instructions table, not a drawing.
- The book prints its arrow as a filled triangle (▶); it is entered as →.
- 02, 03, 06, 08, 09: two-line titles and 09 A's two-line name are joined.
- No LOOK cells.
