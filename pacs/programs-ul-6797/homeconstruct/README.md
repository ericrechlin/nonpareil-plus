# Home Construction Estimating (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-homeconstruct.pdf`, 56 PDF pages,
  SHA-256 `a8cfc263074ee903c70d27db5edb1ce3ec070fc6829831116b88cc2e97142b69`.
- Title as printed (cover): "HEWLETT-PACKARD / HP-67 HP-97 / Users' Library Solutions / Home Construction Estimating".
- Back cover: "Reorder No. 00097-14033 Printed in U.S.A. 00097-90208" (no revision or date printed).
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. All forms are "97 Program Listing I"
with HP-97 key codes; the HP-67 listings are generated twins.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Concrete Volume | 1-4 (5-8) | 57 | 97 | solutions, page 2 (footing sections, total, slab) |
| 02 | Linear to Board Feet Conversion and Costing | 5-8 (9-12) | 47 | 97 | solution(s), page 6 (four lumber sizes and the totals) |
| 03 | Framing Board Feet | 9-12 (13-16) | 95 | 97 | solution, page 10 |
| 04 | Lumber Estimate | 13-18 (17-22) | 77 | 97 | solution, pages 15-16 (thirteen lines and the totals; totals printed on the 97) |
| 05 | Shingle Estimate | 19-22 (23-26) | 79 | 97 | sample problem, page 20 (series totals from 04 stored first) |
| 06 | Wall & Ceiling Areas Estimate | 23-27 (27-31) | 64 | 97 | sample problem, pages 24-25 (fourteen rooms, the exterior, totals printed on the 97) |
| 07 | Wallpaper Estimate | 28-31 (32-35) | 62 | 97 | sample problem, page 29 (series totals stored first) |
| 08 | Drywall and Insulation Estimate | 32-35 (36-39) | 65 | 97 | sample problem, page 33 (series totals from 07 stored first) |
| 09 | Sheathing and Subfloor Estimate | 36-39 (40-43) | 71 | 97 | sample problem, page 37 (series totals from 08 stored first) |
| 10 | Painting Estimate | 40-43 (44-47) | 64 | 97 | sample problem, page 41 (series totals from 09 stored first) |
| 11 | Wood Floor Estimate | 44-47 (48-51) | 94 | 97 | sample problem, page 45 (series totals from 10 stored first) |

## Notes

- The Estimate series (04, 05, 07-11; 06 leaves R1-R3 alone) is one estimate
  run card after card: each card's f A adds its items to the running totals in
  R1 (BF/SF), R2 (material) and R3 (labor). Each script stands alone: it stores
  in R1-R3 the totals the book gives for the previous program and goes on from
  there (the scripts' comments say where the values come from).
- 05 to 07: program 5's example ends with $2822 material (page 20); program 7's
  sample problem (page 29) starts from $2789 material, and its own results
  (2838 = 2789 + 10 + 39) use 2789, so 07's script stores 2789. The 3160 labor
  and 9808 BF/SF agree. The book's figures are kept as printed in both scripts.
- f A ends with PRST: the 97 prints T, Z, Y, X (`print: 7733.00 T` ...) and both
  show the total in X; on the 67 PRST is the stack display. In 05 a key pressed
  straight after it on the emulated 67 was lost (18.00 became 7.00): the script
  waits 10 s first. 06's totals are six PRTX (pauses on the 67): its script
  waits 40 s before the next key.
- f CL REG is f 2 on the 97 and f EEX on the 67: 04's 67 script is hand-written
  for that and without the print: lines.
- 02: the DSP 0 results are written without the point in the book (2713); the
  display shows 2713. The book labels the second D result (856) "Board ft.";
  it is the cost.
- 04: the book doubles A's piece count by hand ("2 X ... 62 pieces"); the
  script keys the 2 ×. The 84 + 44 + 227 = 355 studs are the book's addition.
- 06: label E occurs twice, as printed (gross area after C, net area after D).
- 08: the SET STATUS n is blank (FIX checked); the outputs are FIX 2.
- 10: the book gives no value for f B's display or the exterior hours
  ("125[C]->(hours)"); those steps are keyed without a check.
- 11: the sanding line is not totalled with E (User Instructions: "For sanding,
  skip 15"), as in the book.

No LOOK notes: every KEY ENTRY matches the ROM's printer mnemonic for its code.
No program is on two cards, none needs a data card, and none is formula-settled.

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 7, 02 p. 11, 03 p. 15, 04 p. 21, 05 p. 25, 06 p. 30, 07 p. 34,
08 p. 38, 09 p. 42, 10 p. 46, 11 p. 50. All are typed.

- Program 01's drawing is a blank card (no title, no labels); the book's program title is used, and the labels
  are worked out from the User Instructions table (PDF page 7) and the listing (f A reinitializes: LBL a).
- Programs 04-11 print a line of words above the title ("TOTALS", "LABOR RATE", ...). They are put in the f
  row, each in the column its first letter falls in. On 04 and 05 the line is one centred string ("TOTALS
  LABOR RATE"), which starts in column B and is kept as one label there; on 06-11 the words are separated
  by wide gaps and become separate labels.
- Program 02's only title-line text is "CLEAR WASTE", used as the title.
- No LOOK cells. Every program has a drawing.
