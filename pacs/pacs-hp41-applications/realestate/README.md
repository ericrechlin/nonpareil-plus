# HP-41C Real Estate Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-realestate-en.pdf`
- SHA-256: `a11562a62c5995fb39f0ac2d4411fa7672212cfc82288a8dce20d18b6d1fa9d9`
- Title as printed: HP-41C Real Estate Pac
- Part number and date as printed: 00041-90353 Rev. B, Printed in U.S.A. 3/82
- Module: `REAL-ESTATE.MOD` (module part number 00041-15016), model 41cv. Page numbers
  below are the manual's printed page numbers (PDF page = printed page + 4). The
  Income Property Analysis example also plugs `82143a.mod`, as the manual's keystrokes assume the printer.

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Compound Interest and Loan Amortization (program `$`) | 14-22 | 6 | `01 Compound Interest and Loan Amortization.script` | 76 of 76 checks pass; BEG/END key sequence differs, see below |
| 02 | Internal Rate of Return | 23-26 | 2 (example 1 with a follow-up) | `02 Internal Rate of Return.script` | 33 of 33 pass |
| 03 | Modified Internal Rate of Return | 27-29 | 1 | `03 Modified Internal Rate of Return.script` | 17 of 17 pass |
| 04 | Net Present Value | 30-32 | 1 (with a follow-up question) | `04 Net Present Value.script` | 19 of 19 pass |
| 05 | Depreciation Schedules | 33-36 | 2 | `05 Depreciation Schedules.script` | 32 of 32 pass |
| 06 | Income Property Analysis | 37-45 | 1 (printer) | `06 Income Property Analysis.script` | 151 of 151 pass; printer glyph reading, see below |
| 07 | Graduated Payment Mortgage | 46-47 | 1 | `07 Graduated Payment Mortgage.script` | 18 of 18 pass |
| 08 | Wrap-Around Mortgage | 48-51 | 2 (example 1 with two follow-ups) | `08 Wrap-Around Mortgage.script` | 32 of 32 pass |
| 09 | Home Owner's Equity Analysis | 52-54 | 1 | `09 Home Owners Equity Analysis.script` | 24 of 24 pass |
| 10 | The Rent or Buy Decision | 55-58 | 1 | `10 The Rent or Buy Decision.script` | 24 of 24 pass; 5 values differ from the manual, see below |
| 11 | Price and Yield of a Mortgage Traded at a Discount/Premium | 59-61 | 3 | `11 Price and Yield of a Mortgage at a Discount-Premium.script` | 27 of 27 pass |
| 12 | Annual Percentage Rate of a Loan With Fees | 62-63 | 2 | `12 APR of a Loan With Fees.script` | 14 of 14 pass |
| 13 | Present Value of an Increasing/Decreasing Annuity | 64-66 | 2 | `13 Present Value of an Increasing-Decreasing Annuity.script` | 18 of 18 pass |
| - | Financial Formulas, Program Data, Subroutines | 67-76 | none | no worked example | - |

## Notes

- 01, 11, 12, 13: gold C toggles flag 0 (BEGIN/END) and shows the new mode; E does not
  reset it. The manual presses C once and shows END, but a freshly opened calculator is
  already in END, so one press shows BEGIN. The scripts press C twice where the manual
  wants END from END (checked BEGIN, then END); example 4 of 01 (BEGIN wanted) and example 5
  (END wanted after BEGIN) press it once, as the manual does. Listed in ../README.md.
- 06: with the printer the manual's `R/S*` steps are not needed. The checked printer lines carry
  the runner's reading of the printer font (colon and comma as `#`, sigma as `z`, the
  double-width YEAR lines as `(graphics)`); every number agrees with the manual.
- 10: the manual prints YLD=18.63, $GAIN=4,119.73, VAL=74,267.31, $ APPREC=6.89 and
  B-E RENT=390.75; the module shows 23.33, 5,878.34, 72,396.45, 5.54 and 207.67. The first
  five outputs (PMT, VAL, COMM, RBAL, NCPR) agree. Independent check with the page 72 formula
  supports the module's yield (about 23.3 percent). Listed in ../README.md.
- 04, 07, 02: long prompts show as the last 12 characters (e.g. `P 3=87,500.00?`, `AL1=-45,709.21`).
- Slow computations (IRR, MIRR, wrap-around yield, rent or buy yield) use `wait:`.
