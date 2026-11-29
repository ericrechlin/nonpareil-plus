# HP-41C Math Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-math-en.pdf`
- SHA-256: `a7d527e83998e164444f83c82d56d6c0359fef9ab62c0b37f9177e4fbe813f5a`
- Title as printed: HP-41C Math Pac
- Part number and date as printed: 00041-90034; (c) Hewlett-Packard Company 1979
  (no revision letter or month is printed)
- Module: `MATH.MOD`, model 41cv. Page numbers below are the manual's printed
  page numbers (PDF page = printed page + 2).

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Matrix Operations | 10-16 | 2 | `01 Matrix Operations.script` | 39 of 39 checks pass |
| 02 | Solution to f(x) = 0 on an Interval | 17-20 | 3 | `02 Solution to f(x)=0 on an Interval.script` | 10 of 11 pass; see below |
| 03 | Polynomial Solutions/Evaluation | 21-24 | 4 | `03 Polynomial Solutions-Evaluation.script` | 40 of 40 pass |
| 04 | Numerical Integration | 25-28 | 2 | `04 Numerical Integration.script` | 7 of 7 pass |
| 05 | Differential Equations | 29-33 | 2 | `05 Differential Equations.script` | 25 of 25 pass |
| 06 | Fourier Series | 34-37 | 1 | `06 Fourier Series.script` | 30 of 30 pass |
| 07 | Complex Operations | 38-43 | 4 | `07 Complex Operations.script` | 20 of 20 pass |
| 08 | Hyperbolics | 44-45 | 2 | `08 Hyperbolics.script` | 6 of 6 pass |
| 09 | Triangle Solutions | 46-51 | 3 | `09 Triangle Solutions.script` | 30 of 30 pass |
| 10 | Coordinate Transformations | 52-56 | 2 | `10 Coordinate Transformations.script` | 18 of 18 pass |
| - | Appendix A, Appendix B | 57-61 | none | no worked example | - |

01 and 08 were drafted earlier and have been checked against the page images.

## Notes

- 02, example 1: known difference, listed in ../README.md (module 3.2132, manual 3.2134).
  Examples 2 and 3 pass (example 2's last line, FIX 9 and x<>y, prints no value).
- 07: the manual prints `U=2.500` for the last real part of example 1 (a
  misprint); the check uses `U=2.5000`. Function names with a symbol are keyed on
  the shifted ALPHA keys (`C+` as C shift +, `Z^N` with shift ENTER, `e^Z` with
  the lower-case e on shift LN).
- 05: the prompt `Y0'=?` shows as `Y0.=?` (as the manual prints it).
- 09: `AREA=25,256.2094` and `AREA=1,610.6428` show as their last 12
  positions (`EA=...`, `REA=...`).
- Long prompts and messages are checked as the last 12 characters of the display
  (`NCTION NAME?`, `OOT IS 3.2134`, `WEEN 100.5410`, `O ROOT FOUND`).
- Slow programs (DET, SIMEQ, SOLVE, ROOTS, INTG with n = 30) wait before the check.
