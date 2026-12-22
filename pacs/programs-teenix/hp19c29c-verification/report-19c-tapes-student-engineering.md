# HP-19C printed tapes: Student Engineering (00029-90014)

Book: `hp19c29c-sol-student.pdf`. Scripts: `pacs/programs-teenix/hp19c29c-student-engineering/19c/`.
Tape lines transcribed from HP's page images; folder rerun afterwards.

Every example in this book is printed as an HP-19C tape. All 12 tapes are NORM mode, and none shows
traced program steps. Each `***` result is a PRINT x press: a `keys: PRTx` follows that result's `=>`
line. Every `print:` line was read from the page images at 300 dpi, or 600 dpi for faint digits. The
emulator printed the same value and key text on every checked line: no discrepancies.

| Program | Book p. / PDF p. | Mode | print: checks | Tape lines not checked (first pass) |
|---|---|---|---|---|
| 01 Resistive Reactive | 2 / 6 | NORM | 23 | none (whole tape, from `ENG4`) |
| 02 Impedance Ladder Network | 5 / 9 | NORM | 19 | none (whole tape, from `FIX2`) |
| 03 Standard Resistance | 8 / 12 | NORM | 22 | none (whole tape, from `ENG4`) |
| 04 Exponential Growth Decay | 11 / 15 | NORM | 10 | ex. 1's 7 key lines (`5.-06 ENT↑` to `GSB0`) |
| 05 Equations of Motion | 14-15 / 18-19 | NORM | 16 | ex. 1's 7 key lines (`264.00 STO1` to `GSB4`) |
| 06 Kinetic Energy | 17 / 21 | NORM | 20 | the first line, `GSB2` |
| 07 RPM Torque Power | 20 / 24 | NORM | 14 | the first line, `GSB4` |
| 08 Blackbody Thermal Radiation | 24-25 / 28-29 | NORM | 34 | ex. 1's 8 key lines (`5954.40 STO1` to `GSB4`) |
| 09 Conservation of Energy | 29 / 33 | NORM | 37 | ex. 1's 4 key lines (`25033.407 STO5` to `62.40 GSB1`) |
| 10 MOHR Circle | 33 / 37 | NORM | 9 | `25000.00 ENT↑`, `-5000.00 ENT↑`, `4000.00 GSB1` |
| 11 Polynomial Evaluation | 36 / 40 | NORM | 25 | `CLRG`, `11.00 GSB1` |
| 12 Sin Cos Exp Integrals | 40 / 44 | NORM | 11 | `0.577215665 ST.0`, `0.69 GSB1` |

Total: 240 `print:` checks.

## Why some tapes start late (first pass)

The tapes of 04-12 do not show `FIX2`. In those scripts the `f GSB 2` (FIX 2, added because the
book gives no format keys) shared the first `keys:` line with the example's first keys, and the
script rules allowed additions only, so `switch: 2 2` went after that line and the key lines it
prints were not checked. Where the tape shows that first line's result as `***`, a PRTx after the
switch still checks it: 04 `168.73`, 05 `7.33`, 06 `64.35`, 08 `4.97`, 10 `25524.17`, 12 `0.67`.
01-03 set the format (ENG 4 / FIX 2) in their first line too, but their tapes show `ENG4`/`FIX2`, so
NORM is set before the first keys there and the whole tape is checked.

Results the tape does not print get no PRTx: 07 `GSB 4 => 5251.41` and `GSB 3 => 1.36`; 09
`... 62.4 GSB 1 => 0.00` (ex. 1) and `... 735 GSB 1 => 0.00` (ex. 2); 11 `1 ENTER 2 GSB 3 => 0.00`.

## Notes on reading the tapes

- Symbols written as the emulator prints them: `ENT↑`, `X⇄Y`, `×`, `÷`, `ST.0`.
- Smudged `***` markers (the numbers are clear), checked as `***`: 03 `100.00+03 ***` (p. 8);
  05 `1120.37 ***` (p. 15, looks like `**`); 12 `0.67 ***` and `0.80 ***` (p. 40).
- Faint but legible at 600 dpi: 08 ex. 2 `18887982.00 STO1`, `4670556.56 ***`, `8.43 ***` (p. 25).

## PASS counts (stdout `^PASS line`)

81 before, 321 after (+240). No FAIL lines. `tools/teenix_19c_scripts.py --check` passes.

## Consolidation pass

The FIX 2 now has its own keys line in both the 29C and 19C scripts (keys unchanged), so NORM starts right after it
and every leading tape line listed above is checked (35 lines). 04, 05 and 08's runs were read off pages 11, 14 and
24 again. Every tape in this book is now checked in full.
Folder: 356 checks (stdout `^PASS line`), no FAIL lines.
