# HP-41C Petroleum Fluids Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-petroleum-en.pdf`
- SHA-256: `b39fee029e65d295d505e9fb20bb7fd594b438b405d29047f3670d147344fae1`
- Title as printed: HP 41C Petroleum Fluids Pac
- Part number and date as printed: 00041-90288 Rev. C, English, Printed in U.S.A. 3/83
- Module: `PETROLEUM.MOD` (part 00041-15039), model 41cv. Page numbers below are the manual's printed
  page numbers (PDF page = printed page + 2).
- The pac's labels follow the manual except the bubble point ones: the module's labels are `Pb` and `CPb`
  (manual PBP, CPBP), see the Known differences in `../README.md`. Lowercase letters in labels (TcPc,
  ITcPc, CCOb ...) are keyed with shift in ALPHA; digits and the characters / - * in ALPHA with shift.

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Z Factor | 26-29 | 2 | `01 Z Factor.script` | 14 of 14 checks pass |
| 02 | Gas Isothermal Compressibility | 30-33 | 3 | `02 Gas Isothermal Compressibility.script` | 17 of 17 pass |
| 03 | Gas Formation Volume Factor | 34-38 | 2 | `03 Gas Formation Volume Factor.script` | 19 of 19 pass |
| 04 | Gas Viscosity | 40-43 | 2 | `04 Gas Viscosity.script` | 13 of 13 pass; thousands comma in one check |
| 05 | Pseudocritical Temperature and Pressure From Gas Gravity | 44-49 | 3 | `05 Pseudocritical Temperature and Pressure From Gas Gravity.script` | 37 of 37 pass |
| 06 | Gas Properties From Composition | 50-59 | 2 | `06 Gas Properties From Composition.script` | 45 of 45 pass; thousands comma in 6 checks |
| 07 | Oil Isothermal Compressibility | 60-66 | 3 | `07 Oil Isothermal Compressibility.script` | 44 of 44 pass; Pb label difference |
| 08 | Oil Formation Volume Factor | 68-73 | 3 | `08 Oil Formation Volume Factor.script` | 33 of 33 pass; Pb label, comma |
| 09 | Oil Viscosity | 74-79 | 3 | `09 Oil Viscosity.script` | 22 of 22 pass; Pb label, comma |
| 10 | Gas-Oil Ratio | 80-83 | 2 | `10 Gas-Oil Ratio.script` | 18 of 18 pass; Pb label, comma |
| 11 | Bubble Point Pressure | 84-87 | 2 | `11 Bubble Point Pressure.script` | 11 of 11 pass; Pb label, comma |
| 12 | Two-Phase Formation Volume Factor | 88-93 | 2 | `12 Two-Phase Formation Volume Factor.script` | 26 of 26 pass; Pb label, comma |
| 13 | Water Isothermal Compressibility | 94-97 | 2 | `13 Water Isothermal Compressibility.script` | 15 of 15 pass |
| 14 | Water Formation Volume Factor | 98-101 | 2 | `14 Water Formation Volume Factor.script` | 13 of 13 pass |
| 15 | Water Viscosity | 102-107 | 3 | `15 Water Viscosity.script` | 22 of 22 pass |
| 16 | Gas-Water Ratio | 108-110 | 2 | `16 Gas-Water Ratio.script` | 8 of 8 pass |
| 17 | Rock Compressibility | 112-114 | 2 | `17 Rock Compressibility.script` | 5 of 5 pass |
| 18 | Total Isothermal Compressibility | 116-121 | 2 | `18 Total Isothermal Compressibility.script` | 37 of 37 pass; %SG display width, Pb label |
| 19 | General Purpose, Input, and I/O Subroutines for Programmers | 122-141 | 1 (program ZBU, printer) | `19 General Purpose Input and IO Subroutines for Programmers.script` | 37 of 37 pass; printer comma reading |
| - | Introduction, Inserting and Removing Modules, Format of User Instructions, A Word About Program Usage | 1-11 | none | no worked example | - |
| - | The Petroleum Engineering Unit Management System (Tables 1-3) | 12-24 | none keyed with results (illustrations only: P=?, BG, FT3/SCF? ...); its features are exercised in examples of 02, 07, 15 | no worked example | - |
| - | Program Listings and Flowcharts, Appendices A, B and C | 143-204 | none | no worked example | - |

## Notes

- All 19 scripts pass; no example was dropped.
- Flags 09 (SI units) and 10 (output units prompt), ENG 4 and FIX 4 are set and cleared as the manual says,
  within the same example.
- Slow computations (the Total Isothermal Compressibility pressures) key `R/S` on its own line and check on
  the next empty `keys:` line.
- Example 3 of Oil Viscosity: the manual shows a blank display after the second `R↓`
  (the user's units are not known); it carries no check.
- 19: the manual's listing (steps 01-76) is keyed in program mode with the module's routines as XROMs;
  the printed trace (Tc, Pc, STD T, STD P ... Z, BG, UG at 500 to 2000 PSI) is checked line by line with `print:`.
  The title is printed double-wide and read as `(graphics)`.
