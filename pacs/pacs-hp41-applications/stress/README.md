# HP-41C Stress Analysis Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-stress-en.pdf`
- SHA-256: `3c9034226047c0609740509d118f2f8cb0f709cf88e92b8a9fec89cdde680fc7`
- Title as printed: HP-41C Stress Analysis Pac
- Part number and date as printed: 00041-90131 Rev. B 7/81, Printed in U.S.A.
- Module: `STRESS.MOD`, model 41cv. Page numbers below are the manual's printed
  page numbers (PDF page = printed page + 2).

| NN | Program | Pages | Examples | Script | Status |
|----|---------|-------|----------|--------|--------|
| 01 | Section Properties | 8-17 | 4 | `01 Section Properties.script` | 59 of 59 checks pass |
| 02 | Beams | 18-29 | 4 | `02 Beams.script` (examples 1, 2, 4), `02 Beams (printer).script` (example 3, HP-82143A) | 28 of 28 and 72 of 72 pass |
| 03 | Simply Supported Continuous Beams | 30-38 | 2 | `03 Simply Supported Continuous Beams.script`, `03 Simply Supported Continuous Beams (printer).script` (plot of example 2) | 54 of 54 and 77 of 77 pass |
| 04 | Columns | 40-43 | 2 | `04 Columns.script` | 21 of 21 pass |
| 05 | Mohr Circle Analysis | 44-47 | 1 | `05 Mohr Circle Analysis.script` | 10 of 10 pass |
| 06 | Strain Gage Data Reduction | 48-51 | 2 | `06 Strain Gage Data Reduction.script` | 24 of 24 pass |
| 07 | Soderberg's Equation for Fatigue | 52-54 | 1 | `07 Soderbergs Equation for Fatigue.script` | 9 of 9 pass |
| 08 | RPN Vector Calculator | 55-58 | 2 | `08 RPN Vector Calculator.script` | 17 of 17 pass |
| - | Appendix A, Program Data | 59 | none | no worked example | - |

## Notes

- The programs run in USER mode (the overlay keys A-J are keyed as `A` ... `J`, the shifted
  ones as `shift A` ...). The manual's "ENG 3" and "FIX 2" are keyed with `xeq: ENG` / `xeq: FIX`.
- Known differences, formatting only (listed in ../README.md): Section Properties example 1
  (IX=31.25 for IX=31.25E0), Beams (Y= for y=, X INC? for XINC?).
- 12-character display: long lines show as their last 12 characters (RIGINAL AXIS, AUMAX=...,
  P=345,000,000.0 for SYP=345,000,000.0). The angle symbols show as `?`.
- Columns example 1: the c=0.03 line after A= is shown for about a second and is not checked.
- Beams example 3 and Continuous Beams example 2 (plot): the printed X=/MX= lists are checked
  with `print:`; the plot lines (graphics) are not.
- Continuous Beams example 2 (plot): the manual's footnoted E*I line prints 0.000E0 ("may take any
  value"); the module prints E*I=1.000E0, the value keyed for the earlier spans.
