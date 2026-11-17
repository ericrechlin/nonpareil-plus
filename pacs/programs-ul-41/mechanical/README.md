# HP-41 Users' Library Solutions: Mechanical Engineering

- Manual: `pacs/manuals-ul-41/hp41-ul-mechanical-en.pdf`
- SHA-256: `630f14f34c26201242a36c5e52f22ef7e146bd3579bbc57b3a3a031e3dbbdd5f`
- Title: HP-41 Users' Library Solutions: Mechanical Engineering. Part number as printed on the back cover:
  00041-90090 (no date is printed).
- Book page n is PDF page n + 4.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Gear Forces | 1-8 | 119 | 013 | script (helical, bevel) | ok |
| 02 | Stress on an Element | 9-18 | 204 | 016 | script (rectangular rosette) | ok (41CX: too long for the 41CV import) |
| 03 | Equations of State | 19-26 | 230 | 015 | script (ideal gas, Redlich-Kwong) | known difference (printed value, below); 41CX |
| 04 | Soderberg's Equation for Fatigue | 27-33 | 198 | 010 | script | ok; 41CX |
| 05 | Spring Constant | 34-38 | 82 | 005 | script (both examples) | known difference (printed value, below) |
| 06 | Progression of a Slider Crank | 39-47 | 210 | 016 | script (rows 0, 15, 225 deg) | ok; 41CX |
| 07 | Free Vibrations | 48-55 | 204 | 016 | script | ok |
| 08 | Interference Fits | 56-63 | 174 (prints `END`) | 009 | script (example 1) | ok; 41CX |
| 09 | Linear or Angular Deformation | 64-68 | 92 | 006 | script (linear) | ok |
| 10 | Constant Acceleration | 69-73 | 86 | 004 | script | known difference (printed value, below) |

All ten programs have a worked example, so none is formula-settled. The ROM listing check and the keyed compile agree
with every listing as transcribed; the scripts all pass (`ul_41.py check mechanical`: ok).

## Known differences (printed values in the book's examples; listings are as printed)

- 03 Equations of State, example 1 (book page 21): the book shows P=2.52. P = nRT/V = 0.63 x 83.14 x 1200 / 25000 =
  2.5143, which the calculator shows as 2.51. The script expects 2.51.
- 05 Spring Constant, example 1 (book page 35): the book shows F2=377.50. F2 = F1 + k(X1 - X2) = 225 x (4 - 2.5) =
  337.50, which the calculator shows. The script expects 337.50.
- 10 Constant Acceleration, example 1 (book page 70): the book shows A=7.733 in FIX 2 (three decimals are impossible).
  a = (264 - 51.333 x 4) / 8 = 7.333, shown as 7.33; the book's later results (348.33, 84.33) agree with 7.333. The script
  expects 7.33.

## Printed oddities (listings kept as printed)

- 08 ends with `END` (not `.END.`); 01-07, 09 and 10 end with `.END.`.
- 08 texts `"S:TO="` etc. print a colon (checked at 300 dpi).
- The angle sign in texts (`"CONE\x0D?"`, `"\x0D="`, ...) is the printer's angle character, byte 0x0D (82143A set),
  written `\x0D`; 06 `"d\x0D="` and `"d↑2\x0D="` are as printed. 09 step 88 is the append marker `"⊢="`.
- 02 listing uses duplicate local labels (`LBL 01`, `LBL 02`) as printed.
- Display note: the calculator shows thousands separators (`F=37,500.00`) like the book; scripts check what it shows.

## Programs that need a 41CX

The raw files of 02, 03, 04, 06 and 08 (about 319-359 bytes) do not import on a 41CV; their scripts say `model: 41cx`.
