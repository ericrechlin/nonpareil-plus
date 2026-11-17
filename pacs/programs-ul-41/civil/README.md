# HP-41 Users' Library Solutions: Civil Engineering

- Manual: `pacs/manuals-ul-41/hp41-ul-civil-en.pdf`
- SHA-256: `9deb426e15811fd3e15f52266d0d71267f68f9fad60e828a9681076839a8b666`
- Title: HP-41C Users' Library Solutions: Civil Engineering. No part number or date is printed on the pages
  checked (cover, contents, back pages).
- Book page n is PDF page n + 4.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Steel Column Formula | 1-6 | 112 | 010 | script (metric) | ok |
| 02 | Reinforced Concrete Beams | 7-15 | 222 | 011 | script (41cx) | ok; see book misprint below |
| 03 | Stress in Thick-Walled Cylinders | 16-20 | 58 | 007 | script | ok |
| 04 | Properties of Special Sections | 21-27 | 206 | 004 | script (rectangle, circle) | ok |
| 05 | Compressive Buckling | 28-32 | 82 | 007 | script | ok |
| 06 | Vector Operations | 33-40 | 232 | 008 | script (41cx; addition example) | ok |
| 07 | Beams Fixed at Both Ends | 41-49 | 249 | 011 | script (41cx) | ok |
| 08 | Simply Supported Beams | 50-57 | 207 | 011 | script (41cx) | ok |
| 09 | Cantilever Beams | 58-66 | 221 | 011 | script (41cx) | ok |
| 10 | Bolt Torque | 67-73 | 104 | 010 | script | ok; display separators (below) |

All ten programs have a worked example, so none is formula-settled. `ul_41.py check civil` is clean.
Programs 02, 06-09 exceed the 41CV's default program memory when imported, so their scripts use `model: 41cx`.

## Printed oddities (listings kept as printed)

- Contents lists "Properties of Special Sections" etc. as in the book; 06 is titled "Vectors" in the contents and
  "Vector Operations" on its first page. The file uses the page title.
- 02 uses `LBL 00` and `LBL 01` several times (and 04, 07, 08, 09 repeat local labels); the tape prints them so.
- 02 example, page 9: the keystroke `[STO] -1` is almost certainly `STO 01` (the As register); the script keys STO 01.
- The angle glyph (`∠`) printed in 06 (step 127), 07 (108), 08 (119), 09 (152) and 10 (07) is byte 0x0D, written `\x0D`;
  the emulated display shows it as `?`.
- 01, 02, 03, 04, 05, 06, 07, 08, 09, 10 all end with the printed `.END.`.

## Known differences

None in values. 10 Bolt Torque: the book prints `T=1876.03` and `TMAX=114,335.98`; the calculator shows the digit
separator in both (`T=1,876.03`), and the 12-character display shows the last 12 characters of `TMAX=114,335.98`.
