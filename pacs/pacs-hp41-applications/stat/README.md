# HP-41C Stat Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-stat-en.pdf`
- SHA-256: `5fa33dc0c91b9aff41314438700fc8e558844b0e01a7f4e5ae55ff148122b60c`
- Title as printed: HP-41C Stat Pac
- Part number and date as printed: 00041-90030 Rev. E, printed 8/84
- Module: `STAT.MOD`, model 41cv (the manual names the HP-41C and says the
  modules work in all HP-41 models). Page numbers below are the manual's printed
  page numbers (PDF page = printed page + 2).

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Basic Statistics for Two Variables | 10-13 | 2 (ungrouped, grouped) | `01 Basic Statistics for Two Variables.script` | 36 of 36 checks pass |
| 02 | Moments, Skewness and Kurtosis | 14-17 | 2 (ungrouped, grouped) | `02 Moments, Skewness and Kurtosis.script` | 16 of 16 pass |
| 03 | Analysis of Variance (One Way) | 18-21 | 1 | `03 Analysis of Variance (One Way).script` | 26 of 26 pass |
| 04 | Analysis of Variance (Two Way, No Replications) | 22-25 | 1 | `04 Analysis of Variance (Two Way).script` | 25 of 25 pass |
| 05 | Analysis of Covariance (One Way) | 26-31 | 1 | `05 Analysis of Covariance (One Way).script` | 34 of 34 pass |
| 06 | Curve Fitting | 32-37 | 4 (line, exponential, logarithmic, power) | `06 Curve Fitting.script` | 28 of 28 pass |
| 07 | Multiple Linear Regression | 38-43 | 2 (three and two variables) | `07 Multiple Linear Regression.script` | 17 of 17 pass |
| 08 | Polynomial Regression | 44-49 | 2 (cubic, parabolic) | `08 Polynomial Regression.script` | 17 of 17 pass; see below |
| 09 | t Statistics | 50-53 | 2 (paired t, two means) | `09 t Statistics.script` | 12 of 12 pass |
| 10 | Chi-Square Evaluation | 54-57 | 2 | `10 Chi-Square Evaluation.script` | 7 of 7 pass |
| 11 | Contingency Table | 58-61 | 2 (2 x k, 3 x k) | `11 Contingency Table.script` | 19 of 19 pass |
| 12 | Spearman's Rank Correlation Coefficient | 62-65 | 1 | `12 Spearman's Rank Correlation Coefficient.script` | 4 of 4 pass |
| 13 | Normal and Inverse Normal Distribution | 66-69 | 2 | `13 Normal and Inverse Normal Distribution.script` | 7 of 7 pass |
| 14 | Chi-Square Distribution | 70-72 | 2 | `14 Chi-Square Distribution.script` | 9 of 9 pass |
| - | Appendix A: Program Data | 73 | none | no worked example | - |
| - | Appendix B: Program Labels | 74 | none | no worked example | - |

## Notes

- The display shows the Greek capital sigma as `?`, so the program names (the
  manual's SBSTAT, SMMTUG ... with a sigma) and prompts such as SX=, SY= (sigma
  X, sigma Y) are checked as `?BSTAT`, `?X=354.00` and so on. The program names
  are keyed as XEQ ALPHA, shifted x<>y (the sigma), the letters, ALPHA.
- Every data point (every A or C key) is on a line of its own: the next digit
  must wait until the program has stopped. The manual's mistake corrections (a
  wrong pair keyed with A, then removed with C) are keyed as printed.
- 07, 08: E (solving the normal equations) takes longer than a check waits
  (30 s), so E is keyed on a line of its own and the R2= display is checked on
  the next, empty `keys:` line (07 example 1 only needs it, 08 uses it for both
  examples).
- 08: the estimates show as `Y=17.94` where the manual prints `Y.=17.94` (the
  y-hat dot). The numbers are the manual's.
- 05: the manual shows the program name, a pause, then `NEW I=1.00`; the
  script checks the steady display `NEW I=1.00`.
- The sum-recall steps (RCL 32 ...) of the multiple linear and polynomial
  regression programs print no values and are not scripted.
