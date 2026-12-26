# HP-41C Structural Analysis Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-structural-en.pdf`
- SHA-256: `994bd0910c038d673d222e51d9c7e564b8694cfa2975ec6f80af6cab6e4b140b`
- Title as printed: HP-41C Structural Analysis Pac
- Part number and date as printed: 00041-90124 (no date or revision is printed)
- Module: `STRUCTURAL.MOD`, model 41cv (printer examples also plug `82143a.mod`). Page numbers
  below are the manual's printed page numbers (PDF page = printed page + 4).

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Section Properties | 9-18 | 4 | `01 Section Properties.script` | 103 of 103 checks pass |
| 02 | Beams | 19-30 | 4 (example 3 needs the printer) | `02 Beams.script` (1, 2, 4), `02 Beams (printer).script` (3) | 28 of 28; 72 of 72 pass |
| 03 | Simply Supported Continuous Beams | 31-40 | 2 (with follow-ups and a printer plot) | `03 Simply Supported Continuous Beams.script`, `03 Simply Supported Continuous Beams (printer).script` | 46 of 46; 49 of 49 pass |
| 04 | Settling of Continuous Beams | 41-43 | 1 | `04 Settling of Continuous Beams.script` | 19 of 19 pass |
| 05 | Continuous Frame Analysis | 44-49 | 1 (with the two FIXED runs) | `05 Continuous Frame Analysis.script` | 34 of 34 pass |
| 06 | RPN Vector Calculator | 50-53 | 2 | `06 RPN Vector Calculator.script` | 17 of 17 pass |
| 07 | Steel Column Formula | 54-57 | 2 | `07 Steel Column Formula.script` | 10 of 10 pass |
| 08 | Reinforced Concrete Beams | 58-65 | 4 | `08 Reinforced Concrete Beams.script` | 50 of 50 pass; see below |
| 09 | Reinforced Concrete Columns | 66-71 | 2 | `09 Reinforced Concrete Columns.script` | 37 of 37 pass; see below |
| 10 | Effective Moment of Inertia for Concrete Sections | 72-75 | 2 | `10 Effective Moment of Inertia for Concrete Sections.script` | 25 of 25 pass |
| - | Appendix A, Program Data | 76-81 | none | no worked example | - |

## Notes

- Several checks use the last 12 characters of a long prompt (ORIGINAL AXIS shows as RIGINAL AXIS).
  The checks use `?` for the slope/angle character and `^` for the up arrow in `DF ^ FEM?` and `KU ^ KL?`.
- The plots (printer examples) are graphics and are not checked; the text lines the printer lists are.
  The plot of 03 prints in increments of 10 along span 1.
- 04, 05, 09: the computations (MOMENTS, the moment distribution cycles, the eccentricity
  calculation) take longer than a check waits, so the scripts wait first.
- 01 example 1: the manual prints the principal axis IX as 31.25 (without the E0 the module shows).
- 01 example 3: the manual prints the prompts X4?= and X0?= (its typo for X4=? and X0=?).
- 08 example 3 and 09 example 2, 02 printer: known differences, listed in ../README.md.
