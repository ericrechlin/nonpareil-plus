# HP-41 Users' Library Solutions: Electrical Engineering

- Manual: `pacs/manuals-ul-41/hp41-ul-electrical-en.pdf`
- SHA-256: `964748ba53db1f03e2621f36ff63ec2e52023a8958ddc82b9f5af3c551418ea5`
- Title: HP-41 Users' Library Solutions: Electrical Engineering. Part number and date as printed on the back cover:
  00041-90088 Rev. E 1/84.
- Book page n is PDF page n + 6.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | RC Timing | 1-6 | 125 | 007 | script (555 timer, R) | ok |
| 02 | Frequency Response of a Transfer Function | 7-11 | 98 | 010 | script | ok |
| 03 | Transistor Amplifier Performance | 12-19 | 170 | 023 | script | ok |
| 04 | Class A Transistor Amplifier Bias Optimization | 20-30 | 225 | 017 | script (41CX) | known difference (printed error, below) |
| 05 | Active Filter Design | 31-39 | 135 | 006 | script (high pass) | ok |
| 06 | Butterworth Filter Design | 40-48 | 193 | 016 | script (band pass) | ok |
| 07 | Chebyshev Filter Design | 49-58 | 279 (printed END, no dot) | 013 | script (low pass, 41CX) | ok |
| 08 | Bode Plot of Butterworth and Chebyshev Filters | 59-66 | 194 | 016 | script (6-pole band pass) | ok; script needs `wait: 3` (below) |
| 09 | Transmission Line Calculations | 67-76 | 219 | 012 | script (exact solution) | ok |
| 10 | Transmission Line Impedance | 77-80 | 104 | 004 | script (examples 1-3) | ok |

All ten programs have a worked example, so none is formula-settled. `ul_41.py check electrical` is clean.

## Known differences

- 04 Class A Transistor Amplifier Bias Optimization, step 136: the tape prints `RCL 19` (checked at 400 dpi). Register 19
  is outside SIZE 017, so the calculator stops with NONEXISTENT at the `100 R/S` of the example where the book shows
  `RE=115.E0`. With `RCL 10` in place of `RCL 19` the whole example matches the book (RE, RL, R2, R1, AP; this was run once
  to settle the cause, the listing keeps the printed step). The script expects NONEXISTENT; the T, I and H MAX?/H MIN?
  prompts before that point match the book.

## Printed oddities (listings kept as printed)

- Steps that show the angle glyph in text (02 step 80, 03 step 152, 08 step 82, 09 steps 148 and 210) are written
  `\x0D` (byte 0x0D of the 82143A set); the checks accept them and the displays read `?` in the script.
- 07 prints `279 END` (no dot); the other nine end with `.END.`. 03 and 07 use duplicate local labels (`LBL 01`,
  `LBL 02` ...) exactly as printed; the 41 searches forward from the calling step.
- 04 and 07 exceed the 41CV import size; their scripts use `model: 41cx`.
- 08 script: after `XEQ BODE` the display shows `?` before the program has stopped at its first PROMPT, and the first key
  pressed is lost. The script has `wait: 3` before keying the filter type. (The same program prompts and works as
  printed on a real 41; this is a script-timing matter, not a listing difference.)
- 06 and 08 values are displayed by the 41 without the printer's spacing (`N=6.000E0`, `C=16.48E-6`), and the 12-character
  display shows a long prompt as its last 12 (`1=C3=1.000E-6` for 05's `C1=C3=`).
