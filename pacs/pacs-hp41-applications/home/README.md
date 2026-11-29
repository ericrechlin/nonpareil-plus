# HP-41C Home Management Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-home-en.pdf`
- SHA-256: `e43e522ca3e23ade0e3a4537eb6f4db0d63c9617073f970d3d08fc37d5fa5b2c`
- Title as printed: HP-41C Home Management Pac
- Part number and date as printed: 00041-90126 (no revision or date is printed)
- Module: `HOME-MGT.MOD`, model 41cv. Page numbers below are the manual's printed
  page numbers (PDF page = printed page + 4).

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Home Budgeting | 10-18 | 1 (January: forecasts, four weeks, summaries, year-to-date) | `01 Home Budgeting.script` | 165 of 165 pass; see below |
| 02 | Travel Expense Record | 19-24 | 1 (September 17-21, 1979) | `02 Travel Expense Record.script` | 137 of 137 pass; see below |
| 03 | Stock Portfolio Evaluation | 25-30 | 1 | `03 Stock Portfolio Evaluation.script` | 53 of 53 pass; see below |
| 04 | Checking Account Reconciliation | 31-33 | 1 | `04 Checking Account Reconciliation.script` | 18 of 18 pass |
| 05 | Your Financial Calculator | 34-58 | text walk-through (pages 38-43) and examples 1-12 | `05 Your Financial Calculator.script` | 124 of 124 pass |
| 06 | Accumulated Interest and Remaining Balance | 59-62 | 1 | `06 Accumulated Interest and Remaining Balance.script` | 27 of 27 pass |
| 07 | Home Owner's Equity Analysis | 63-65 | 1 | `07 Home Owners Equity Analysis.script` | 24 of 24 pass |
| 08 | The Rent or Buy Decision | 66-69 | 1 | `08 The Rent or Buy Decision.script` | 20 of 20 pass |
| 09 | Tax Free Individual Retirement Account (IRA) or Keogh Planning | 70-72 | 1 | `09 Tax Free IRA or Keogh Planning.script` | 13 of 13 pass |
| 10 | The True Cost of an Insurance Policy | 73-74 | 1 | `10 True Cost of an Insurance Policy.script` | 9 of 9 pass |
| - | Appendix A: Program Data | 75 | none | no worked example | - |
| - | Appendix B: Storage of Data | 76-77 | none | no worked example | - |
| - | Appendix C: Formulas | 78- | none | no worked example | - |

## Notes

- 01, 02, 03: the optional magnetic card steps (store and read with the HP 82104A card
  reader) are not scripted; they need a card reader and physical cards, and the manual says to
  skip them without a reader.
- 01: the manual prints keystrokes for the forecasts of the first three categories and for
  week 1. The other forecasts and weeks 2-4 are keyed from the data table on page 15
  ("continue as above"); that reproduces the printed totals (ACTUAL=1,773.82, SURPLUS=13.82,
  JAN NET=59.20, TAX DED.=220.47). The summary lines the manual elides with dots are checked at
  the ends only. The year-to-date summary is not itemised by the manual.
- 02: day 1 and the summaries are the manual's keystrokes; days 2-5 are keyed from the table
  on page 22 (the daily totals and category sums reproduce the printed values).
- 03: the manual prints keystrokes for three of the five stocks; PETS and ARF come from the
  data table on page 28. The keystroke list shows `132` without R/S for WWI's price (the
  display column shows BETA=? after it), so 132 R/S is keyed.
- Prompts and results longer than the 12-position display are checked as the right-hand end
  (for example `LODGING EXP=?` as `ODGING EXP=?`, `DATE:9.171979` as `DATE: 9.171979`); the
  angle and "not equal" signs show as `?`.
