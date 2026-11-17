# HP-41 Users' Library Solutions: Control Systems

- Manual: `pacs/manuals-ul-41/hp41-ul-control-en.pdf`
- SHA-256: `9a32fcb0e1162cb554d095e8f77766f3f9e19a16032c09089607269fd1e3cf71`
- Title: HP-41 Users' Library Solutions: Control Systems. Part number and date as printed on the back
  cover: 00041-90092 Rev. B 10/83.
- Book page n is PDF page n + 6.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Frequency Response of a Transfer Function | 1-5 | 98 | 010 | script | ok |
| 02 | Bode of Transfer Function that has Each Pole and Zero Given | 6-11 | 100 | 008 | script | ok |
| 03 | Frequency Response of a Third over a Fourth Order Transfer | 12-20 | 196 | 012 | script (both examples, 41CX) | known difference (printed display typo, below) |
| 04 | Bode of Third-Order over Third-Order Times S^N Transfer Function | 21-27 | 126 | 010 | script | ok |
| 05 | Routh Test for Continuous and Discrete Time System Stability | 28-35 | 130 | 026 | script (PSE column not checked) | ok |
| 06 | Convert Frequency Response: Open Loop, Closed Loop | 36-41 | 60 | 007 | script (three cases) | ok |
| 07 | Aid to Root Locus Plots I: Real Poles | 42-48 | 106 | 009 | script (iterative, `wait:`) | ok |
| 08 | Aid to Root Locus Plots II: Complex Poles | 49-55 | 117 | 009 | script (iterative, `wait:`) | ok |
| 09 | Classical Control Gains | 56-61 | 93 | 009 | script (open and closed loop) | ok (FIX 2 set by the user) |
| 10 | First Order Regulator | 62-67 | 59 | 005 | script (three cases) | ok |
| 11 | Second Order Regulator | 68-76 | 123 | 010 | script (two cases) | known difference (printed prompt, below) |

All eleven programs have a worked example, so none is formula-settled. `ul_41.py check control` is clean:
raw files current, ROM listing and keyed compile agree, every script passes.

## Known differences and printed oddities

- 03, example (page 14): the book prints `FREQ=1.000` for the third frequency; every other FREQ line has four
  decimals and the calculator shows `FREQ=1.0000` (FIX 4). The script expects what the calculator shows.
- 03 is 382 bytes, too long for the 41CV import; its script uses `model: 41cx`.
- 11 step 14: the tape prints `"b"` (no question mark, checked at 300 dpi) but the book's example display shows
  `b?`. The listing is as printed and the script expects `b`.
- 11 step 01: the printed wrap shows a speck after `REG`; read as the space of `REG 2` (the instructions name `REG 2`).
- 09 step 87: the tape prints a slashed zero (`T0=`); the book's example text reads `TO=`. Listing as printed.
- 09 steps 62, 68, 77: the texts have two leading spaces (`"  P"`, `"  PI"`, `"  PID"`), measured at 300 dpi.
- 08: the book prints thousands separators (`K=2,749.323`); the calculator shows `2749.323`.
- The angle sign in the texts of 02, 03, 04, 06 (and 01 step 80) is character 0x0D, written `\x0D`
  (the same byte the other books use); the display check shows it as `?`.
- 09 and 10 set no display format: the examples show two decimals, so the scripts key FIX 2 first.
- 04 step 86 reads `FC? 00` (0 and 9 are easy to confuse in the scan; the example only matches with 00).
- Every program ends with `.END.` as printed except 03, which prints `END`.
