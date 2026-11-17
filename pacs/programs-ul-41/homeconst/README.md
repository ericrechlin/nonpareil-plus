# HP-41 Users' Library Solutions: Home Construction Estimating

- Manual: `pacs/manuals-ul-41/hp41-ul-homeconst-en.pdf`
- SHA-256: `44d78f6d6c156da79de234a7d0ce619dd6a1633f49788bd11a9639ac1df8c819`
- Title: HP-41 Users' Library Solutions: Construction Estimating (cover), Home Construction Estimating (contents and back cover).
  Part number and date as printed on the back cover: 00041-90096 Rev. B 11/80.
- Book page n is PDF page n + 6. Each program: description/example, User Instructions, Program Listings,
  Registers/Status/Flags page, barcode page (the barcode pages are not transcribed).

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Concrete Volume | 1-5 | 46 | 004 | script | ok |
| 02 | Linear to Board Feet Conversion and Costing | 6-10 | 62 | 002 | script (four lumber sizes) | known difference (printed error, below) |
| 03 | Framing Board Feet | 11-16 | 82 | 005 | script | ok (display formatting, below) |
| 04 | Lumber Estimate | 17-22 | 91 (no END printed) | 006 | script | ok |
| 05 | Shingle Estimate | 24-29 | 78 | 006 | script | ok |
| 06 | Wall & Ceiling Areas Estimate | 30-35 | 49 | 005 | script (all eight rooms) | ok |
| 07 | Wallpaper Estimate | 36-41 | 65 | 005 | script | ok |
| 08 | Drywall and Insulation Estimate | 42-47 | 63 | 005 | script (texturing and insulation runs completed from the book's description) | ok |
| 09 | Sheathing and Subfloor Estimate | 48-53 | 76 | 006 | script (walls and floor runs completed from the book's description) | ok |
| 10 | Painting Estimate | 54-59 | 73 | 007 | script | ok |
| 11 | Wood Floor Estimate | 60-65 | 66 | 006 | script | ok |

All eleven programs have a worked example, so none is formula-settled. `ul_41.py check homeconst` is clean (raw current,
ROM listing agrees, keyed compile agrees, scripts pass).

## Known differences

- 02 example (page 7): the book prints `TOTAL COST=3007.75`; the four printed costs (718.95, 856.07, 228.96, 203.78) sum to
  2007.76 and the calculator shows 2,007.75 (the leading 3 is a misprint). The script expects the calculator's value.
- Display formatting, no effect on values: the 41 shows digit separators (`B.F.=2,713.00`, as the book also prints in 02 and 04),
  and 03's FIX 0 result as `9,289.` where the book prints `9289 B.F.`.

## Printed oddities (listings kept as printed)

- 04 prints 91 steps ending at `RTN`, no END (the page ends there); the compiler adds the END.
- 06 example: the book's display column is one row out of step after `TOTAL=446.` (the `OPENINGS ?` prompt is not shown and an
  extra `LENGTH ?` row appears). The script keys A at each TOTAL prompt, which is what the program does, and reproduces every
  printed result (all eight rooms, 1,989 / 2,716 / 1,269).
- 08 and 09: the book elides the middle runs of the example ("..."). They are keyed from the book's own description; the printed
  totals (126.00 / $418.00 / $1,553.00 / $1,971.00 and 135.00 / $1,187.00 / $753.00 / $1,940.00) all come out.
- Prompt texts are written as printed, e.g. `"SIZE <XX.X> ?"`, `"LIN. <> B.F."`.
- 11 step 33 is `ARCL L` (the LASTX register), as printed.
