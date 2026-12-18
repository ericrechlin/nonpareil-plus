# HP-12C Real Estate Applications Handbook

157: every program in the book with a numbered-step listing (13; the rest of the book is keystroke procedures,
including "Payments of an Increasing Annuity" on book page 76, which reuses program 12's listing).

- Manual: `pacs/manuals-voyager/hp12c-realestate-en.pdf`
  (https://literature.hpcalc.org/community/hp12c-realestate-en.pdf), SHA-256
  `464e7448b2197bb041b397ff0153fc02b513d93ac26399f3e2ab4b228c09a4c4`. Community colour scan; the text layer is OCR
  with errors, so every step was read twice: the PDF's own layer and tesseract 5.3.4 on a 400-dpi render of the page
  (800-dpi single-row zooms where the two disagreed), with the worked examples as the final check. Book page n is
  PDF page n + 2.
- Title page: *HP-12C Real Estate Applications Handbook* by Mark H. Goldman and Stephen D. Messner, part
  00012-90015 Rev. B, March 1984, (c) Hewlett-Packard Company 1982.

| NN | Program | Book pages | Steps | Example | Status |
|----|---------|-----------|-------|---------|--------|
| 01 | Annual Percentage Rate of a Loan With Discount Points | 22-24 | 17 | page 24: APRs 16.28, 15.61, 16.71 | ok |
| 02 | Loan Amortization Program | 25-26 | 7 | page 26: three-year schedule, interest/principal/balance per year | ok |
| 03 | Before-Tax Yield on Wrap-Around Loans | 27-30 | 28 | page 29: 1.62 periodic, 19.48 annual | ok |
| 04 | Wrap-Around Loan Interest Rate | 30-32 | 28 | page 32: composite rate 1.02 periodic, 12.20 annual | ok |
| 05 | Quick Estimate of After-Tax Cash Flows | 34-37 | 39 | page 37: 876.90, 673.99, 457.13 for years 1-3 | ok |
| 06 | Estimating Debt Service for an Income Participation Loan | 43-45 | 24 | page 45: five years, 0.00/60,000.00 through 4,033.30/64,033.30 | ok |
| 07 | Mortgage-Equity (Ellwood) Analysis | 48-51 | 47 | page 51: c = 0.029643, r = 0.127767, R = 0.115454 | ok |
| 08 | Band of Investment Analysis | 52-54 | 22 | page 54: 0.143580, revised 0.142471 | ok |
| 09 | Cash Flow Before Taxes or Cash Throw Off | 62-65 | 28 | page 65: NOI/CFBT pairs for years 1-3 | ok |
| 10 | Cash Flow After Taxes (Quick Estimate) | 65-68 | 23 | page 67: CFAT for years 1-5, balance 390,652.96 | ok |
| 11 | The Accelerated Cost Recovery System (ACRS) | 69-70 | 3 | page 70: deductions 75,000.00 and 82,500.00, bases 750,000.00 and 667,500.00 | ok |
| 12 | Present Value of an Increasing Annuity | 73-76 | 27 | page 75: 73,990.43 ordinary, 74,915.31 beginning-of-period | ok |
| 13 | Computing the Exact Value of n | 95-97 | 25 | page 97: n = 165.89, full precision 165.8880344 | ok |

All 13 listings load and read back through the emulated 12C, and every printed display of every worked example is
reproduced exactly (130 checks). The listings keep the book's space-separated DISPLAY style; the 12C's own display
uses commas.

Notes:

- Shifted functions the script key map has no legend for are pressed by keycode: `f #34` = f CLEAR FIN,
  `f #11` = f AMORT, `g #12` = g 12÷, `f #12` = g 12× when gold.
- 02's first (partial) year is keyed by hand (`3 f AMORT`); from year 2 the program itself stops at its two R/S
  steps to show interest, then principal, then balance (three R/S presses per year).
- 10's straight-line deduction is keyed as `420000 ENTER 15 ÷ STO 1` (the book prints the two display rows
  420,000.00 and 28,000.00).
- Programs whose steps are all exercised by their examples: all 13 above. The only input branch no example tests is
  13's beginning-of-period mode (`1 STO 0` instead of `0 STO 0`; steps 07-08 run with 0 in the example) and a
  non-zero FV in 13 (steps 12-15 run with FV = 0). Listing 13's steps were settled by dual OCR alone on those rows,
  so its listing is marked: listing not checked against the page image beyond dual OCR (steps all run; the BEGIN and
  FV branches are untested by the book's example).
- The book's footnote (page 66) points to "a more detailed program for cash flows after taxes" in the HP-12C
  Solutions Handbook page 14 - that is the next book, `hp12c-solutions`.
