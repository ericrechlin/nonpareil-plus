# Forestry (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-forestry.pdf`, 60 PDF pages,
  SHA-256 `ce14ad8d51635eb3203bea9d2b37650c1ace3364c94e765d8e6477cd92648f72`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / Forestry".
- Back cover: "Reorder No. 00097-14034 Printed in U.S.A. 00097-90209 Revision B 3-78".
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. All ten forms are "97 Program Listing"
with HP-97 key codes; the HP-67 listings are generated twins.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Log Volume in Cubic Feet, Cubic Meters, or Board Feet | 1-4 (5-8) | 85 | 97 | sample problem, page 2 |
| 02 | Lumber Scale - Board Feet Recoverable from a Log | 5-9 (9-13) | 112 | 97 | sample problem, page 7 |
| 03 | Logging Calculations - Doyle's Method | 10-13 (14-17) | 58 | 97 | sample problems 1-2, page 11 |
| 04 | Cruiser's Stick for Forest Mensuration | 14-17 (18-21) | 63 | 97 | sample problems (a)-(b), page 15 (67 script hand-written: CF 1) |
| 05 | True Productivity of a Natural Coniferous Forest | 18-22 (22-26) | 70 | 97 | sample problem, page 20 |
| 06 | Mean Annual Increment of Douglas-Fir and Certain Pine Forests | 23-26 (27-30) | 91 | 97 | sample problems a-d, page 24 |
| 07 | Mean Annual Increment of Various Forests | 27-30 (31-34) | 95 | 97 | sample problems a-j, page 28 |
| 08 | Standing and Running Skyline Loadcarrying Capability | 31-35 (35-39) | 98 | 97 | sample problems 1-2, pages 32-33 |
| 09 | Latitude & Longitude from Geological Survey Map | 36-41 (40-45) | 119 | 97 | solutions 1-4, page 38 |
| 10 | Traverse, Inverse, and Sideshots | 42-54 (46-58) | 221 | 97 | the seven examples, pages 43-51 (printed values on the 97; 67 script hand-written) |

## Notes

- Displays. Where the book writes a result without the FIX decimals (400,
  4200, 13", 4.5 logs, 56° 45' 00") the scripts check the display as FIX
  shows it (400.00, 56.4500 ...); the values are the book's.
- 03: the book's 4200 (hectare total) is keyed as 10.5 × after the trees per
  hectare, as the Solution does.
- 04: flag 1 keeps the log length keyed at the first R/S; example (b) clears it
  first (CF 1: `f GTO 1` on the 97, `h + 1` on the 67, so the 67 script is
  hand-written). The User Instructions change step 031 (3 to 1) for metres; the
  listing is the feet version, as printed.
- 06: steps 015-024 key .012207163; the Program Description prints
  .012207165. Kept as printed (Note line); the examples pass.
- 07: the listing keys 1.9402941 and 1.7178571 where the Program Description
  prints the slopes 1.940291 and 1.718571; the listing's values give the book's
  results (with the description's alder slope, problems d and i would show 32.04
  and 49.22). Step 037's KEY ENTRY is faint; the code 08 and the constant
  12.0388 settle 8.
- 08: problem 1 states a haulback tension of "2000 pounds"; the Solution keys
  20000, which gives the book's 10516.67. The script follows the Solution.
- 09: steps 076-084 key 111415.13; the Program Description prints
  P = 111415.3 cos L. Kept as printed (Note line); the examples pass.
- 10: the listing is printed sideways (pages 53-54). Step 057's code is
  printed 63 (a faded 03); KEY ENTRY 3 and "360 + AZ" settle 03. The examples
  of the seven routines run in the book's order on one calculator; f a / f b
  toggle flags 0 / 1, and where an earlier example left a flag the other way
  the script presses the key again, as the book's footnote says ("If you don't
  get the output shown, repeat the step"). The printed values are checked with
  `print:` on the 97. C, L, delta and R after f e are printed by PRINT STACK
  (step 204), which labels them T, Z, Y, X where the book's page writes "***".
  The 67 script is hand-written: no print: lines, R↓ / x≷y keyed as h 8 / h 7,
  and a 60 s wait after each run, since each -x- (the 97's PRINTx) pauses
  about 5 s on the 67 and the last value paused stays in the display.

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 7, 02 p. 12, 03 p. 16, 04 p. 20, 05 p. 25, 06 p. 29, 07 p. 33,
08 p. 38, 09 p. 43, 10 p. 46.

- The detector listed PDF page 40 for program 09 (the Operating Limits box, not a card); the drawing is on
  page 43.
- Program 10's User Instructions page (PDF 46) is printed sideways (landscape) and the detector missed it;
  the card is at the left of the page and was read with the page turned.
- Program 09's title runs over two lines ("... GEOL. SURVEY" / "MAP").
- No LOOK cells. Every program has a drawing.
