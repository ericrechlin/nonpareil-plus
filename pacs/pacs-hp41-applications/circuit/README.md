# HP-41C Circuit Analysis Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-circuit-en.pdf`
- SHA-256: `e028e52897a96f9ba037e467f7cdd8ee96c07986a3fb21453ca150e829f37ffd`
- Title as printed: HP-41C Circuit Analysis Pac
- Part number and date as printed: 00041-90118 Rev. C 6/81
- Module: `CIRCUIT.MOD`, model 41cv. Page numbers below are the manual's printed
  page numbers (PDF page = printed page + 4). Examples that use the HP-82143A
  printer have their own script (extra `module: 82143a.mod`); the results and
  plots go to the printer, so only the prompts the display still shows are checked.

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | General Network Analysis Program (GNAP) | 8-19 | 4 | `01 General Network Analysis Program.script` (example 1, no printer) | 44 of 44 checks pass |
| 01 | GNAP, printer examples | 14-19 | (examples 2, 3, 4) | `01 General Network Analysis Program (printer).script` | 48 of 48 pass |
| 02 | Ladder Network Analysis Program (LNAP) | 20-28 | 3 | `02 Ladder Network Analysis Program.script` (examples 2, 3) | 37 of 37 pass |
| 02 | LNAP, printer example | 25-26 | (example 1) | `02 Ladder Network Analysis Program (printer).script` | 12 of 12 pass |
| - | Appendix A Register Usage | 29-32 | none | no worked example | - |
| - | Appendix B Subroutines | 33-35 | none | no worked example | - |

## Notes

- The display is 12 characters: long prompts and results show as their last
  12 characters (`BS=54.00,100.00` for `STUBS=...`, `=5,000.00+J0.00` for
  `ZL=...`). The manual's angle sign shows as `?` (`?=-5.77` for `L=-5.77`).
  Numbers show with a trailing decimal point in FIX 0 (`N=4. B=7.`).
- Slow steps: the GNAP and LNAP list functions and the printed plots take
  longer than a check waits, so the script waits first (`wait:`).
- The `10 USER sqrt USER CHS` keystrokes (USER mode off, the square root key,
  USER back on, change sign) enter the negative multiplicative frequency
  increment 10^(1/2), 10^(1/4) or 10^(1/8) as in the manual.
- GNAP example 4 (printer): scripted in full. The program line `GTO H<F>` keys `<` and `>`
  as the shifted I and J keys in ALPHA; `PRPLOTP` runs and the script checks that the
  printer starts a plot. The plot itself is printer graphics with no value to check.
- LNAP example 1 (printer): scripted in full. The label `PVdB` keys its lowercase `d` as
  the shifted D key in ALPHA. The plot is printer graphics with no value to check.
- GNAP examples 2, 3 and the plots of the manual are printer graphics; no
  values are printed in the manual to check.
