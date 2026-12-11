# Real Estate (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-realestate-en.pdf
  (item https://literature.hpcalc.org/items/1086), 100 PDF pages, 34,053,799 bytes,
  SHA-256 `ff7dc9983a68c7dfe48b178d86613a532ae8477fd99b6c254de56e9677997b7b`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Real Estate".
- Back cover: "00075-90070 Printed in U.S.A.", reorder no. 00075-13010; undated. Every
  listing carries a revision comment dated 11/01/82.
- Book page N is PDF page N + 6. Table of contents on PDF page 5.
- Author, as the table of contents names them: "Tom Brundage/Bill Olsen; Real Estate
  Microcomputing Systems, Inc." (all eight programs).
- The book never names the HP-75 files (no `LOAD`/`RUN` with a name, and no name in the
  listings' heading comments). The file names below come from a list of the distributed
  disc's files (00075-12019).

The listings are printed by an HP-75 printer, 35 characters a line; each was
read from the scan by eye and its spacing counted cell by cell on the page image.
No disc copy was available to cross-check: the transcription rests on the scan,
the spacing check and the worked examples.

| NN | Title | File | Author | Lines | Listing book pages (PDF) | Example book pages (PDF) | Verification |
|----|-------|------|--------|-------|--------------------------|--------------------------|--------------|
| 01 | Income Property Analysis | PTY | Tom Brundage/Bill Olsen | 317 | 10-18 (16-24) | 2-4 (8-10) | sample problem: all inputs, the three years' income and cashflows, the summary, sale price, proceeds and IRR |
| 02 | Estimate of Buyer's Costs | BUYER | Tom Brundage/Bill Olsen | 115 | 27-29 (33-35) | 20-22 (26-28) | sample problem: all entries, the results, then View of every item |
| 03 | Seller's Costs and Net Equity | SELLER | Tom Brundage/Bill Olsen | 97 | 38-40 (44-46) | 31-33 (37-39) | sample problem: all entries, the results, then View of every item |
| 04 | Internal Rate of Return | IRRPV | Tom Brundage/Bill Olsen | 128 | 46-48 (52-54) | 42-43 (48-49) | sample problem: IRR, View of every item, then Run again for the NPV at 22% |
| 05 | Rent vs. Buy | RENTBUY | Tom Brundage/Bill Olsen | 110 | 56-58 (62-64) | 50-51 (56-57) | sample problem: all 17 entries and the four results |
| 06 | Variable Payment Mortgage Amortization Tables | VARPAY | Tom Brundage/Bill Olsen | 137 | 65-68 (71-74) | 60-61 (66-67) | sample problem: all 16 monthly rows, both year-end totals, View |
| 07 | Variable Interest Rate Mortgage | VARINT | Tom Brundage/Bill Olsen | 140 | 75-78 (81-84) | 70-71 (76-77) | sample problem: all 11 monthly rows, both year-end totals, View |
| 08 | Loan Schedule | LOAN | Tom Brundage/Bill Olsen | 157 | 85-88 (91-94) | 80-81 (86-87) | sample problem: payment solved, all 14 monthly rows, both year-end totals, View |

Every example passes on the emulated HP-75: the book's results, displayed as
the programs show them. The amortization rows of 06-08 are shown on the display
(the sample answers N to the printout question); the printed tables (answer Y)
need an HP-IL printer and are not checked. On an HP-75 whose HP-IL loop was never
assigned, 06-08 stop after the last row at their `DISPLAY IS "*"` line with ASSIGN IO
needed; `CONT` to the line each listing's note names goes on to the menu, as the
examples do.

## Not as printed

None.

## Notes on the book

- **Variable Payment Mortgage, Variable Interest Rate Mortgage, Loan Schedule:** after the
  last year-end total, lines 1060, 1090 and 1270 run `DISPLAY IS "*"`. On an HP-75 whose
  HP-IL loop was never assigned this stops with "ASSIGN IO needed", so the Run/View/End menu
  the book shows does not appear. The lines ship as printed; each listing's note says to
  type `CONT 1340`, `CONT 1370` or `CONT 1540` to reach the menu, and the examples do that.
- **Income Property Analysis:** the proceeds (lines 2370, 2480, 2930) use a fixed `.94`; the
  sales commission input only enters the tax term T (line 2360). The sample uses 6%, so the
  results agree. The View screen shows the proceeds rounded to whole dollars (line 2930).
- **Seller's Costs and Net Equity, line 700:** `IF NUM(Q$)=8 THEN 900` sends BACK at
  "Total est. costs" in the review into the DATA lines; as printed, and not used by the example.
  Three review displays are longer than the display line, so the number appears on its own
  after the label.
- **Internal Rate of Return:** the problem statement gives an NPV of $170.98; the solution
  table and the program give 171.01.
- **Variable Payment Mortgage:** the table prints "P=320/18" for 320.18. Line 470 rejects 1 as
  the number of payments.
- **Loan Schedule:** the notes and references (PDF page 90) say "no more than 10 different
  payments" and that payment numbers must increase, which do not fit this program. The
  program's comments print "sosolve" (line 690) and "using then following" (line 610).
- **Seller's Costs and Net Equity:** the description page prints "receipt on cost items" for
  "receipt or cost items".
- **Rent vs. Buy:** the user instructions say "If 'R' is pressed, goto step 14" for step 1,
  and "Yearly rent?" for the "Annual rent" prompt.
- The solution tables write many displays loosely (spacing, case, punctuation, trailing
  zeros, e.g. "Percent as downpayment?" for "Percent as down payment?", "Final sale price
  90792.40" for 90792.4, "Hold period (years)?" for "Holding period (years)", "Cashflow"
  for "Cash flow", "Term is 1 year and 2 months" for "Term is 1 years 2 months"); the
  examples match the programs' real displays.
- In this print the letter I sometimes looks like the digit 1 (`NEXT 1`, `V(1)` in BUYER and
  SELLER); it is read as I where the HP-75 or the sample's results require it.
