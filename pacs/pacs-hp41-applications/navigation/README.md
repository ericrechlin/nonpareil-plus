# HP-41C Navigation Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-navigation-en.pdf`
- SHA-256: `b63af509315e8c1b4ca98b3ee25bb26efc24cb74734fb255fa41500275786c9f`
- Title as printed: HP-41C Navigation Pac
- Part number and date as printed: 00041-90120, Printed in U.S.A. (no date or
  revision letter is printed)
- Module: `NAVIGATION.MOD`, model 41cv. Page numbers below are the manual's printed
  page numbers (PDF page = printed page + 4).

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Great-Circle Course and Distance | 12 | 1 | `01 Great-Circle Course and Distance.script` | 6 of 6 pass |
| 02 | Great-Circle Position | 13 | 1 | `02 Great-Circle Position.script` | 7 of 7 pass; known differences |
| 03 | Rhumb-Line Course and Distance | 14-15 | 1 | `03 Rhumb-Line Course and Distance.script` | 7 of 7 pass |
| 04 | Rhumb-Line Position | 16 | 1 | `04 Rhumb-Line Position.script` | 8 of 8 pass; known differences |
| 05 | Great-Circle Plotting and Voyage Planning | 17-23 | 3 | `05 Great-Circle Plotting and Voyage Planning.script` | 137 of 137 pass; known differences |
| 06 | Dead Reckoning | 24-25 | 1 | `06 Dead Reckoning.script` | 8 of 8 pass; known differences |
| 07 | Sight Reduction | 26-27 | 1 | `07 Sight Reduction.script` | 17 of 17 pass; known difference |
| 08 | Perpetual Almanac (Stars, Sun, Planets, Moon) | 28-29 | 1 (three bodies) | `08 Perpetual Almanac.script` | 15 of 15 pass; known differences |
| 09 | Almanac Interpolater | 30-34 | 1 | `09 Almanac Interpolater.script` | 14 of 14 pass; known difference |
| 10 | Sight Reduction Table | 35-36 | 3 | `10 Sight Reduction Table.script` | 16 of 16 pass |
| 11 | Calendar Functions | 37 | 1 | `11 Calendar Functions.script` | 3 of 3 pass |
| 12 | Greenwich Sidereal Time | 38 | 1 | `12 Greenwich Sidereal Time.script` | 6 of 6 pass |
| 13 | Star Almanac | 39-40 | 2 | `13 Star Almanac.script` | 38 of 38 pass |
| 14 | Fundamental Arguments | 41 | none | no worked example | - |
| 15 | Astronomical Coordinate Conversion | 42-44 | 2 | `15 Astronomical Coordinate Conversion.script` | 18 of 18 pass; known difference (manual typo) |
| 16 | Longitude to Latitude | 45 | 1 | `16 Longitude to Latitude.script` | 6 of 6 pass |
| 17 | Input/Output Routines | 46-48 | none | no worked example | - |
| - | Appendix A (Almanac Objects), Appendix B (Data Structure) | 49-51 | none | no worked example | - |

## Notes

- NN follows the manual's contents. The Great-Circle Plotting and Voyage Planning
  examples 1 (GCPLOT), 2 and 3 (GCPLAN) share one script, as do the sub-examples of
  the other programs.
- The module shows an `e=` (eccentricity) prompt first for GCPLOT, GCPLAN and DR, which the
  manual's step lists do not have. R/S keeps e=0 (a sphere).
- The manual's results are printer listings and show seconds one lower than the module
  in many places (the module rounds to the second, the listing truncates). Independent
  spherical/rhumb-line formulas agree with the module. Every such value is written
  in the script's comments.
- Where the manual's SIZE box is too small for the keys it prints (Great-Circle Plotting
  and Voyage Planning's GCPLAN 011, Longitude to Latitude 011, GST 011, Star Almanac 011)
  the script sets the SIZE the program needs (see each script).
- Subroutine entries named `*SRT`, `*STAR` and `D+T` are keyed with the star
  (shift, multiply) and plus (shift, +) characters of ALPHA as the manual's tables print them.
- Not checked: the printer listings, since the examples are run without a printer.
- Known differences are listed in `../README.md`: seconds rounding (02, 04, 05, 06), the
  Sight Reduction intercept (07), the planets' GHA/DEC (08), the Venus sight "toward" (09)
  and the obliquity key line misprint (15).
