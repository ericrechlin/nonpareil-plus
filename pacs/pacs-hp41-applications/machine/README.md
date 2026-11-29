# Machine Design Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-machine-en.pdf`
- SHA-256: `20cbb2db0a1ab9a61bcb967f5f369079259c4cfbff0e0be5f5709e36ade703a6`
- Printed title: HP-41C Machine Design Pac (Hewlett-Packard)
- Part number and date as printed on the back cover: 00041-90123 Rev. B 6/81
- Module run: `MACHINE.MOD` (00041-15020, rev. A), on a 41cv

Page numbers are the manual's own printed pages (PDF page = printed page + 4).

| # | Program | Pages | Examples | Script | Status |
|---|---|---|---|---|---|
| 1 | Circular Cams | 7-18 | 1 | `01 Circular Cams.script` | passes (181 checks); the manual's listing skips points, the script presses R/S through them |
| 2 | Generation of a Four Bar Linkage | 19-21 | 1 | `02 Generation of a Four Bar Linkage.script` | passes (11 checks) |
| 3 | Progression of a Four Bar System | 22-28 | 2 | `03 Progression of a Four Bar System.script` | passes (49 checks) |
| 4 | Progression of a Slider Crank | 29-32 | 1 | `04 Progression of a Slider Crank.script` | passes (23 checks); the last PHI: line is checked as the display's last 12 digits (HI:=...) |
| 5 | Gear Forces | 33-37 | 2 (helical, spiral bevel) | `05 Gear Forces.script` | passes (19 checks) |
| 6 | Standard External Involute Spur Gears | 38-41 | 1 | `06 Standard External Involute Spur Gears.script` | passes (13 checks) |
| 7 | Helical Spring Design | 42-50 | 2 | `07 Helical Spring Design.script` | passes (64 checks), with two known differences: K=16.16E0 misprint, and the back-arrow check shows 4.000 00 |
| 8 | Forced Oscillator With Arbitrary Function | 51-55 | 2 | `08 Forced Oscillator with Arbitrary Function.script` | passes (52 checks); the driving functions are keyed into program memory as the manual does |
| 9 | Coordinate Transformation | 56-58 | 1 | `09 Coordinate Transformation.script` | passes (20 checks) |
| 10 | Points on a Circle | 59-61 | 1 | `10 Points on a Circle.script` | passes (53 checks), all 16 points |
| 11 | Circle by Three Points | 62-63 | 1 | `11 Circle by Three Points.script` | passes (9 checks) |
| 12 | Unit Conversions | 64-67 | 5 | `12 Unit Conversions.script` | passes (7 checks) |

Notes:

- Digits (and `-`, `*`, `/`) in ALPHA are keyed with shift, so the labels `GEN4BAR`, `4BAR` and
  `3POINTS` are keyed as `XEQ ALPHA ... ALPHA` by hand in scripts 02, 03 and 11, and the Unit
  Conversions strings are keyed the same way.
- The cam angle symbol shows as `?`, and prompts are checked as the last 12 display digits.
- Appendix A (program data) has no examples.
