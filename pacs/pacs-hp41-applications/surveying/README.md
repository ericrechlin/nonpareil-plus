# HP-41C Surveying Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-surveying-en.pdf`
- SHA-256: `0810fa40200848352dacdf104b8d4f48a074fba5b6567274da321bf1b7527633`
- Title as printed: HP-41C Surveying Pac
- Part number and date as printed: 00041-90038 Rev. B 1/80
- Module: `SURVEY.MOD`, model 41cv. Page numbers below are the manual's printed
  page numbers (PDF page = printed page + 4).

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Traverse, Inverse and Sideshots | 10-29 | 6 (bearing traverse, closure, field angle traverse, inverse, sideshots, curved sides) | `01 Traverse, Inverse and Sideshots.script` | 162 of 164 pass; see below |
| 02 | Compass Rule Adjustment | 30-33 | 1 | `02 Compass Rule Adjustment.script` | 23 of 23 pass |
| 03 | Transit Rule Adjustment | 34-37 | 1 | `03 Transit Rule Adjustment.script` | 33 of 33 pass |
| 04 | Intersections | 38-43 | 2 | `04 Intersections.script` | 32 of 32 pass |
| 05 | Curve Solutions | 44-47 | 2 | `05 Curve Solutions.script` | 19 of 19 pass |
| 06 | Horizontal Curve Layout | 48-55 | 2 | `06 Horizontal Curve Layout.script` | 54 of 54 pass |
| 07 | Vertical Curves and Grades | 56-59 | 1 (with two follow-up questions) | `07 Vertical Curves and Grades.script` | 23 of 24 pass; see below |
| 08 | Resection | 60-63 | 1 | `08 Resection.script` | 18 of 18 pass |
| 09 | Predetermined Area | 64-68 | 2 | `09 Predetermined Area.script` | 28 of 28 pass |
| 10 | Volume by Average End Area | 70-73 | 1 | `10 Volume by Average End Area.script` | 40 of 40 pass; see below |
| 11 | Volume of a Borrow Pit | 74-77 | 1 (sections 1-3 printed) | `11 Volume of a Borrow Pit.script` | 28 of 28 pass |
| 12 | Coordinate Transformation | 78-81 | 2 | `12 Coordinate Transformation.script` | 31 of 31 pass; see below |
| - | Appendix A: Program Data | 82 | none | no worked example | - |
| - | Appendix B: Subroutines | 83-86 | none | no worked example | - |
| - | Appendix C: Formulas and References | 87-100 | none | no worked example | - |

## Notes

- 01 (page 27) and 07 (page 59): known differences in display formatting, listed in ../README.md.
- 10: the manual prints "Etc., Etc." after the first points of stations 2 and 3. The remaining
  elevation/distance pairs are read from the cross-section figure on page 71 and reproduce the
  printed areas 216.00 and 321.50 exactly.
- 11: the manual works only sections 1-3 and states the final total (10,457.88 cubic feet);
  the other sections are not printed, so only 1-3 are scripted.
- 12: the keystroke list of example 1 prints `12507.72` for the easting of point 4; the data
  table gives 2507.720, which is keyed (the printed result matches).
- Prompts and results longer than the 12-position display are checked as the right-hand end
  (for example `DIST1=` as `IST1=`); the angle symbol shows as `?`; `STA 1` shows as `STA1`.
