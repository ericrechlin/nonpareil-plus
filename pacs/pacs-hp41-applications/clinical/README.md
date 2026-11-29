# HP-41C Clinical Lab and Nuclear Medicine Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-clinical-en.pdf`
- SHA-256: `21734b3583b8a3a8cb175978b24dee6f3e5ae23f952e251ab0ac40b4caf3dc7e`
- Title as printed: HP-41C Clinical Lab and Nuclear Medicine Pac
- Part number and date as printed: 00041-90127 (back cover); no date is printed
- Module: `CLINICAL.MOD` (00041-15024), model 41cv. Page numbers below are the manual's
  printed page numbers (PDF page = printed page + 4; the first program pages are 11 ff.).

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Beer's Law | 11-13 | 1 (with reprint) | `01 Beers Law.script` | 14 of 14 checks pass |
| 02 | Body Surface Area | 14-16 | 2 | `02 Body Surface Area.script` | 16 of 16 pass |
| 03 | Creatinine Clearance | 17-20 | 2 | `03 Creatinine Clearance.script` | 23 of 23 pass |
| 04 | Blood Acid-Base Status | 21-24 | 1 (with reprint) | `04 Blood Acid-Base Status.script` | 21 of 21 pass |
| 05 | Oxygen Saturation and Content | 25-29 | 3 | `05 Oxygen Saturation and Content.script` | 16 of 16 pass |
| 06 | Red Cell Indices | 30-31 | 1 | `06 Red Cell Indices.script` | 7 of 7 pass |
| 07 | Total Blood Volume | 32-34 | 1 (with reprint) | `07 Total Blood Volume.script` | 15 of 15 pass |
| 08 | Thyroid Uptake | 35-39 | 2 (the second with reprint) | `08 Thyroid Uptake.script` | 36 of 36 pass |
| 09 | Radioactive Decay Corrections | 40-43 | 2 | `09 Radioactive Decay Corrections.script` | 11 of 11 pass |
| 10 | Radioimmunoassay | 44-51 | 1 (six standards, two unknowns) | `10 Radioimmunoassay.script` | 80 of 80 pass |
| 11 | Basic Statistics | 52-55 | 2 | `11 Basic Statistics.script` | 28 of 28 pass; see below |
| 12 | Chi-square Evaluation and Distribution | 56-60 | 1 | `12 Chi-square Evaluation and Distribution.script` | 15 of 15 pass |
| 13 | t Statistics | 61-65 | 2 (with their t Distribution follow-ups) | `13 t Statistics.script` | 42 of 42 pass |
| 14 | t Distribution | 66-68 | 2 | `14 t Distribution.script` | 10 of 10 pass |
| - | Program Data (Appendix) | 69 | none | no worked example | - |

## Notes

- The display shows the not-equal sign (PTNT#=?) as `?` and the angle-bracket glyph of
  I<x>, F<x>, P<x> as `<X>`. The manual's printer-only lines (in parentheses) do not show
  without a printer, so they are not checked. Long prompts show as their last 12
  characters (the checks use the shown tail).
- 05, 08, 09: in ALPHA mode a digit is keyed with shift (the manual's "I shift 1 shift 3
  shift 1"). The `xeq: NAME` form cannot type the digit of O2SAT, so 05 gives its keys one
  by one.
- 08: the manual's ACTIV DIFF CORR / PRERAD CORR messages are shown briefly before the
  %UPTAKE line on the same R/S, so only the %UPTAKE line is checked.
- 09: the manual prints `ISOTOPE=?` after the E key of example 2; the display shows
  `ISOTOPE?` (same prompt as the start).
- 11: known difference, listed in ../README.md (STD ERROR vs STD ERR in example 2).
