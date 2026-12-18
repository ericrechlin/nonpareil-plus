# HP-12C Solutions Handbook

157: every program with a numbered-step listing. 33 listings; the rest of the book is keystroke procedures
(Refinancing, Wrap-Around Mortgage, Before-Tax Cash Flows, Before-Tax Reversions, Constant Amount to Principal,
Add-On to APR and back, Variable Rate Mortgages, Skipped Payments, Initial Deposit, Number of Periods to Deplete,
Periodic Deposits and Withdrawals, Compounding Periods Different From Payment Periods, the Canadian Mortgage
sections, Logarithmic and Power curve fits (reusing the Exponential fit program's data entry), Standard Error of
the Mean, and the Gompertz/Smoothing data-entry procedures).

- Manual: `pacs/manuals-voyager/hp12c-sh-en.pdf`
  (https://literature.hpcalc.org/community/hp12c-sh-en.pdf), SHA-256
  `9a3ea0da3c3c34c395b595da5918ee6c44df6b59021b087a709ce3665aa61cca`. Grayscale community scan; the text layer is
  OCR with errors, so every step was read twice: the PDF's own layer and tesseract 5.3.4 on 400-dpi renders
  (800-dpi single-row zooms where they disagreed). Book page n is PDF page n + 2.
- Title page: HP-12C Solutions Handbook, 00012-90009 Rev. F, July 1987.

All 33 listings load and read back through the emulated 12C. Scripts (worked examples keyed and every
printed display checked):

| NN | Program | Book pages | Steps | Example | Status |
|----|---------|-----------|-------|---------|--------|
| 01 | After-Tax Cash Flows | 14-17 | 67 | pages 17-19: Example 1 ATCF years 1-10 (-1,020.88 ... 1,746.81); Example 2 (straight-line, years 1-5) | ok (the earlier listing carried a stray first step and lacked step 67) |
| 02 | After-Tax Net Cash Proceeds of Resale | 19-21 | 48 | page 22: ATNCPR 911,372.04 | ok (the payment is 6,524.92; the scan's OCR prints -6.5624.92) |
| 03 | Add-On Rate Loan With Credit Life | 27-29 | 78 | pages 27, 29: add-on rate 7.63; Example 1: -107.42, 116.02, -651.10, 12.39 | ok (steps 04 and 57 corrected) |
| 04 | Interest Rebate - Rule of 78's | 30-32 | 26 | page 32: rebate 5.81, balance 190.84 | ok |
| 05 | Graduated Payment Mortgages | 32-35 | 77 | page 35: monthly payments and balances, years 1-5, then -572.90 | ok (step 17 corrected) |
| 06 | Savings Account Compounded Daily | 44-46 | 37 | pages 45-46: balances 125.00 through 285.56, interest 5.56 | ok |
| 07 | Lease vs. Purchase | 49-51 | 48 | pages 52-53: net lease advantage -150.49 | ok (full example keyed) |
| 08 | Break-Even Analysis | 54-57 | 23 | page 58: break-even volume 8,235.29 | ok (the gross-profit part of the example is not keyed; see below) |
| 09 | Operating Leverage | 58-60 | 10 | page 60: 11.77 and 1.70 | ok |
| 10 | Profit and Loss Analysis | 60-63 | 47 | page 63: 67.90, 18.67; 58.26, 13.66; 58.26 | ok |
| 11 | After-Tax Yield | 65-66 | 31 | page 67: after-tax yield 8.53 | ok |
| 12 | Discounted Notes | 67-69 | 30 | pages 69-70: price 96.45, yield 8.09; then 8.84 | ok |
| 13 | Simple Moving Average (m elements) | 70-73 | 39 | page 71: Example 1 by keystrokes (171,393.33 ... 234,460.00) | ok (step 38 is the 12-element STO .2; the book prints no example for the listing itself) |
| 14 | Simple Moving Average (3 elements, Example 2's modified listing) | 73-74 | 12 | page 74: averages 171,393.33 through 234,460.00 | ok |
| 15 | Seasonal Variation Factors (quarterly) | 74-76 | 25 | pages 76-77: every quarter's factor and the four two-year averages | ok |
| 16 | Seasonal Variation Factors (monthly) | 76-78 | 49 | - | listing only (the book prints no example; an extra step 39 in the earlier transcription removed) |
| 17 | Gompertz Curve Trend Analysis | 79-81 | 71 | page 82: a 0.004, b 0.65, c 373.92, 10th year 349.09, 12th 363.36 | ok |
| 18 | Forecasting With Exponential Smoothing | 83-85 | 43 | pages 86-87: alpha .5 trial (cumulative error 23.61) and the alpha .25 forecast 26.16 | ok |
| 19 | Markup and Margin Calculations | 88-90 | 14 | pages 89, 91: Examples 1-2 and the 38.00 / 30% margin program example | ok |
| 20 | List and Net Prices With Discounts | 91-93 | 16 | pages 92-93: third discount 10.51, net 0.89, new net price 1.66 | ok |
| 21 | Exponential Curve Fit | 94-96 | 27 | pages 95-97: correlation 0.95, A 27.34, B 0.31, growth 0.36, year 7 232.35 | ok (steps 06, 10, 13, 25 corrected to g y-hat,r) |
| 22 | Mean, Std Dev, Std Error for Grouped Data | 102-104 | 16 | pages 103-104: mean 199.44, standard deviation 5.97, standard error 0.37 | ok (step 09 is 43 0 as printed: g x-bar; the listing was right) |
| 23 | Chi-Square Statistics | 105-107 | 8 | pages 106-107: chi-square 5.00 | ok |
| 24 | Normal Distribution | 108-110 | 29 | page 109: Q(1.18) 0.12, Q(2.1) 0.02 | ok (steps 02, 03, 12, 15 corrected) |
| 25 | Covariance | 110-112 | 16 | pages 110-112: Sxy -354.14, S'xy -303.55 | ok (steps 06 and 09-14 corrected) |
| 26 | Permutation | 112-113 | 9 | page 113: 10P4 = 5,040.00 | ok |
| 27 | Combination | 113-114 | 12 | page 114: 7C3 = 35.00 | ok |
| 28 | Random Number Generator | 114-115 | 17 | page 115: 0.83, 0.56, 0.27, 0.04, 0.20 | ok |
| 29 | Homeowner's Monthly Payment Estimator | 116-118 | 22 | pages 116-118: -672.16; -638.33; -582.45 | ok (step 02 corrected; the example row 10 STO 2 restored) |
| 30 | Tax-Free IRA or Keogh | 119-121 | 34 | page 122: 290,730.34 ... 4,959.00 | ok |
| 31 | Stock Portfolio Evaluation and Analysis | 122-125 | 62 | pages 125-126: four stocks, then 45,731.25 ... 0.77 | ok |
| 32 | Learning Curve for Manufacturing Costs | 130-132 | 49 | pages 130, 133: 434.51; r 0.89, 299.14, 280.00 | ok |
| 33 | Queuing and Waiting Theory | 133-138 | 63 | page 138: P0 0.06, Pb 0.65, Lq 2.59, L 4.99, T 4.16, P(wait) 0.36 | ok (step 35 is STO 2, the first row on book page 137; the listing is complete) |

Image check (vision-s): every listing above flagged for a view of the page was re-read against the page images (130-dpi
renders, steps compared line by line with the DISPLAY column); the corrections are noted in each listing's `# Note:`.
Listing 33's "missing step 35" was not missing: it is the first row of the table on book page 137. 08's gross-profit
path and the Logarithmic/Power fit procedures were not part of this pass.

Notes:

- Shifted functions the key map has no legend for are pressed by keycode: `f #34` f CLEAR FIN, `f #35` f CLEAR REG,
  `f #11` f AMORT, `g #11` g 12x, `g #12` g 12÷, `g #33 nn` g GTO nn, `g 5` M.DY.
- `43 3` is g n! (factorial, blue on the 3 key) in listings 26 and 27; `43 24` is g FRAC in listing 28.
- 08's gross-profit path (g GTO 05 in the book) does not reproduce from the keyed sequence as this scan prints it;
  the break-even path (g GTO 10) is keyed and verified. The remaining part is flagged above.
- 02's monthly payment: the ROM gives -6,524.92; the scan's text layer garbles it to -6.5624.92.
