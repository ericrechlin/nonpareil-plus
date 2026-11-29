# HP-41C Financial Decisions Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-financial-en.pdf`
- SHA-256: `c3767eb872c3010a4cb3b98a03332a27276b41faae2a4d933850faef29919df3`
- Title as printed: HP-41C Financial Decisions Pac
- Part number and date as printed: 00041-90042 Rev. B 1/80
- Module: `FINANCE.MOD`, model 41cv. Page numbers below are the manual's printed
  page numbers (PDF page = printed page + 4).

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Compound Interest Solutions | 12-18 | 3 | `01 Compound Interest Solutions.script` | 30 of 30 checks pass |
| 02 | Internal Rate of Return | 19-22 | 2 | `02 Internal Rate of Return.script` | 45 of 45 pass |
| 03 | Modified Internal Rate of Return | 23-25 | 1 | `03 Modified Internal Rate of Return.script` | 15 of 17 pass; see below |
| 04 | Net Present Value | 26-28 | 1 (with a follow-up question) | `04 Net Present Value.script` | 28 of 28 pass |
| 05 | Loan Amortization Schedules | 29-32 | 2 | `05 Loan Amortization Schedules.script` | 49 of 49 pass |
| 06 | Straight Line Depreciation | 33-34 | 1 | `06 Straight Line Depreciation.script` | 27 of 27 pass |
| 07 | Declining Balance Depreciation | 35-37 | 2 | `07 Declining Balance Depreciation.script` | 33 of 33 pass |
| 08 | Sum-of-the-Years'-Digits Depreciation | 38-39 | 1 | `08 Sum-of-the-Years-Digits Depreciation.script` | 11 of 11 pass |
| 09 | Bonds | 40-43 | 1 (with two follow-up questions) | `09 Bonds.script` | 23 of 23 pass |
| 10 | Days Between Dates | 44-45 | 1 (365 day, then 360 day year) | `10 Days Between Dates.script` | 10 of 10 pass |
| - | Financial Formulas (Appendix A) | 46-50 | none | no worked example | - |
| - | Program Data | 51 | none | no worked example | - |

## Notes

- 03: known difference, listed in ../README.md (MIRR prompt order).
- 05: the manual prints the rounded payment as `-1350.68`; the display shows
  `-1,350.68` (FIX 2 with separator), so the check uses that.
- Several checks use the last 12 characters of a long prompt (display width), e.g.
  `OTL GROUPS=?`, `AMT=30,000.00?`.
