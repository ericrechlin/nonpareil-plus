# HP-41C Thermal and Transport Science Pac: the manual's examples

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-thermal-en.pdf`
- SHA-256: `d3ca89dd63ff5fa8bc57511d722802e8581dc24b0518e96dea2db09d4608750d`
- Title as printed: HP-41C Thermal & Transport Science Pac
- Part number and date as printed: 00041-90122 Rev. C English, Printed in Singapore 8/84
- Module: `THERMAL.MOD` (HP-41CV, no other module needed; the manual's printer steps are the "R/S if you do not have a printer" ones)
- Page numbers below are the manual's own (PDF page = printed page + 2).
- Unit strings are keyed in ALPHA: digits as `shift <digit>`, `-` as `shift -`, `/` as `shift /`, `*` as `shift *`.
  The manual prints the water routine as H20 and the unit as FTH20 with a zero; the letter O is meant (the module has H2O).

| Program | Pages | Examples | Script | Status |
|---|---|---|---|---|
| Unit Management System | 8-16 | 3 (-SI and SI- in meters/feet, the same with the "to" operator; the F=MA program) | `01 Unit Management System.script` | 37 of 37 checks pass. The F=MA program (pages 15-16) is keyed in PRGM mode (in ALPHA the plain keys 2 and 3 type = and ?) and run: F=341.89 LBF. |
| Equations of State | 17-22 | 4 (ideal gas, ideal gas with units and a second pressure, two Redlich-Kwong) | `02 Equations of State.script` | 69 of 69 pass. One known difference (example 1 menu letter). |
| Polytropic Processes for an Ideal Gas | 23-24 | 1 | `03 Polytropic Processes.script` | 14 of 14 pass. One known difference (T1 = 291.48 K, the manual prints 291.49). The manual's USER, 1/x, USER is keyed as XEQ 1/X (the script parser does not accept a key named 1/x). |
| Isentropic Flow for Ideal Gases | 25-27 | 2 | `04 Isentropic Flow.script` | 21 of 21 pass. |
| Conduit Flow | 28-33 | 2 | `05 Conduit Flow.script` | 24 of 24 pass. |
| Energy Equation for Steady Flow | 34-38 | 2 | `06 Energy Equation for Steady Flow.script` | 31 of 31 pass. One formatting known difference (0.56 HP). |
| Heat Exchangers | 39-47 | 2 | `07 Heat Exchangers.script` | 57 of 57 pass. Long outputs (AU=31.6E3 BTU/HR*F) are checked as the last 12 characters. |
| Black Body Thermal Radiation | 48-51 | 1 | `08 Black Body Thermal Radiation.script` | 29 of 29 pass. |
