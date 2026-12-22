# HP-19C printed tapes: Mechanical Engineering (00029-90013)

Book PDF: `hp19c29c-sol-mechanical.pdf`. Folder: `pacs/programs-teenix/hp19c29c-mechanical/19c`.
Tape lines transcribed from HP's page images; folder rerun afterwards.

Every tape in this book is a NORM-mode tape. In each script `switch: 2 2` comes right after
`keys: f GSB 2` (FIX 2, which no tape shows). Each `value ***` line is a `keys: PRTx` placed after
that stop's `=> value` line; displays the tape doesn't print as `***` get no PRTx (the GSB 1 / GSB 4
set-up displays 5251.41, 1.36, 1.00, 2.38, 2.74). Every `print:` line was read from a page image
zoomed to 260-300 dpi, and each tape is used up exactly (a trailing probe printed nothing).

| Program | Book page / PDF page | Tape mode | `print:` checks |
|---|---|---|---|
| 01 RPM Torque | 1 / 5 | NORM, results via PRTx | 15 |
| 02 Critical Shaft Speed | 5 / 9 | NORM, results via PRTx | 16 |
| 03 Linear Progression | 9 / 13 | NORM, results via PRTx (the book skips 45-180 degrees, and so does the script) | 29 |
| 04 Spur Gear | 13 / 17 | NORM, results via PRTx | 15 |
| 05 Belt Length | 17 / 21 | NORM, results via PRTx | 27 |
| 06 Reversible Polytropic | 20 / 24 | NORM with PRST | none in this pass: see below |
| 07 Isentropic Flow | 24 / 28 | NORM, results via PRTx | 23 |
| 08 Hear Transfer | 28 / 32 | NORM, results via PRTx | 34 |
| 09 Blackbody Thermal Radiation | 32-33 / 36-37 | NORM, results via PRTx | 42 |
| 10 Conservation of Energy | 37 / 41 | NORM, results via PRTx | 41 |

Total: 242 `print:` checks in 9 programs. No printed value differs from the book.

## 06 Reversible Polytropic (book page 20, PDF page 24)

- The book's tape reads: `1.43 GSB1`, `8.50 1/X`, `GSB3`, `PRST`, `8.50 T`, `0.12 Z`, `2.51 Y`,
  `21.33 X`, `RCL8`, `300.00 ×`, `752.96 ***`, `RCL5`, `1.00 ×`, `21.33 ***`.
- The 19C script, translated from the 29C script, reviews the stack with four R↓, as the book's note
  says to do on the 29C ("for 29C manually review the stack"). On the 19C the book's example prints
  the stack with PRST instead: a genuine 19C/29C difference in the example, not an emulator one.
  With NORM on, the translated keys print `1.43 GSB1`, `8.50 1/X`, `GSB3`, `R↓` x4, `RCL8`,
  `300.00 ×`, `RCL5`, `1.00 ×`.

## Notes

- Symbol spelling: the book's glyphs are written with the emulator's characters for the same key:
  `ENT↑`, `÷`, `×` (the book prints a small `x`), `X²`, `R↓`, `1/X`.
- Keyed entries print as keyed, on the tape and on the emulator: `30.+06 ENT↑` (30 EEX 6),
  `386.088 GSB5`, `5.6693-12 STO4`, `1.71312-09 STO4`, `25033.407 STO5`, `9.80665 STO6`.
- 04 Spur Gear: the tape shows `8.00 ENT↑` for the diametral pitch; the script keys 8.
- No tape was illegible.

## PASS counts (stdout `^PASS line`)

72 before, 314 after (+242). No FAIL lines. `tools/teenix_19c_scripts.py --check` passes.

## Consolidation pass

06 Reversible Polytropic: the 19C script follows the book's 19C example: PRST (f PRTx) after GSB 3, which prints the
stack as `8.50 T`, `0.12 Z`, `2.51 Y`, `21.33 X`, in place of the 29C's four R-down. The substitution is explicit: the
script names the four 29C lines it replaces with `# 19C instead of:` comments, which `teenix_19c_scripts.py --check`
compares. The whole tape (14 lines) is checked. Folder: 324 checks, no FAIL lines.
