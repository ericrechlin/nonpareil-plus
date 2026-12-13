# Thermal and Transport Sciences (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-thermal.pdf`, 76 PDF pages,
  SHA-256 `3c61cefa806faa27206bd94af94546cb1de082a78519886840b4cfc47b90c7db`.
- Title as printed (cover/page 76): "THERMAL AND TRANSPORT SCIENCES", Hewlett-Packard HP-67/HP-97 Users' Library Solutions.
- Back cover (PDF page 76): "Reorder No. 00097-14023 Printed in U.S.A. 00097-90198 Revision B 1-78".
- Book page N is PDF page N + 4. Table of contents on PDF page 4 (book page ii).

Eleven programs, all transcribed. Programs 01-04, 06-09 and 11 are "97 Program Listing" forms (HP-97 printer
tapes); 02, 05 and 10 are hand-written "67" forms with HP-67 codes. Scripts that differ per model are hand-written.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Psychrometric Properties | 1-10 (5-14) | 224 | 97 | sample problems 1-6, pages 4-5 (English and SI data cards keyed) |
| 02 | Psychrometric Calculations for Water in Air | 11-15 (15-19) | 222 | 67 | solutions 1 and 2, page 12 |
| 03 | Equations of State | 16-21 (20-25) | 213 | 97 | examples 1-4, page 18 |
| 04 | Isentropic Flow for Ideal Gases | 22-27 (26-31) | 159 | 97 | examples 1-2, page 24 (same program as Aeronautical Engineering 04) |
| 05 | Saturated Steam Properties | 28-33 (32-37) | 219 | 67 | solutions 1-3, page 30 (data card keyed) |
| 06 | Conduit Flow | 34-40 (38-44) | 193 | 97 | examples 1-2, page 37 |
| 07a | Parallel and Counter Flow Heat Exchangers (card 1) | 41-49 (45-53) | 209 | 97 | examples 1-2, pages 44-45 |
| 07b | ... (card 2 side 1, parallel-counter-flow) | 50 (54) | 174 | 97 | example 1, page 44 (`load:`) |
| 07c | ... (card 2 side 2, cross-flow) | 51 (55) | 173 | 97 | example 1, page 44 (`load:`) |
| 08 | Energy Equation for Steady Flow | 52-55 (56-59) | 92 | 97 | sample problem, page 53 |
| 09 | Flow with a Free Surface | 56-60 (60-64) | 193 | 97 | sample problems 1-2, page 57 |
| 10 | Pipe Slide-Rule | 61-65 (65-69) | 223 | 67 | sample problem, page 62 |
| 11 | Force at Bends and Fittings | 66-69 (70-73) | 59 | 97 | sample problem, page 67 |

## Notes

- 01, 05: the data cards are not printed as such; 01's constants are from page 9, 05's from the REGISTERS table on page 32 (the book's equation page has 391.6063 for one constant, the table 391.6036; the table value reproduces the book's 376.001).
- 02: the program constants are in program memory (steps 173-222); f a stores them.
- 07: a four-segment, two-card program. 07a holds the controller (steps 1-104) and the parallel/counter-flow segment (113-209); 07b and 07c are the card 2 segments over steps 113 onward. Steps 105-112 are blank on the forms; they are keyed as R/S so the printed step numbers stay. The loader's card change does not keep flag 1, so in example 2 the book's `CLx f E` shows 0.00 and a second f E gives 1.00 (noted in the script). 07b's step 156 prints KEY CODE +35 (a misprint for -35, the KEY ENTRY x settles it).
- 07c's cross-flow AU takes several minutes (the script waits).
- 08: kept as printed: step 020 is GSB 4 where the other input labels have GTO 4, and step 024 is STO 3 where STO 4 might be expected; the book's example does not depend on them.
- 10: step 111's KEY ENTRY reads "STO ÷ 6" but the KEY CODE is 33 61 06 (STO +). The code as printed gives the book's 100.82; STO ÷ (33 81 06) does not. Transcribed with the printed code (comment in the listing); it is still to be settled. The form prints only every tenth step number.
- 09: each input stops the program with X = 0, so the script expects 0.00 00 after an input (SCI 2); the results match the book (1.01 01 and 2.20 00).
- 04: step-for-step the same as Aeronautical Engineering program 04; the script is that book's.

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p10 (p13 is a second card with no labels),
02 p17, 03 p23, 04 p29, 05 p35 (a second card, "CARD TWO", at the bottom of the same page, no labels),
06 p42, 07a, 07b, 07c p51 (one empty card for the three; p50 prints their two cards), 08 p58, 09 p62, 10 p67, 11 p72. Every program
draws a card. The detector also lists p19 (02), p44 (06) and p53 (07), which are program listings.

- 04, 06 and 07a-07c are HP's own Mechanical Engineering Pac cards, which the book prints pasted into the page
  (white on black): 04 is ME1-21A, 06 ME1-22A, and 07's two cards (PDF p50) ME1-23A1 and ME1-23A2. The white
  squares on each page decode to the pac card's code (223, 224, 225, 226 = 40 x 5 + card), so each block gives
  `pac:` and `card:` and the card draws those squares. The double-headed mark before the labels of 04 and 06
  is set ⇔, as on the pac cards. The pac cards also print a gold f row and their ID, which the book's
  black-and-white pictures do not show; neither is added.
- 02 and 05 are handwritten. 07a-07c: the drawing on p51 is one empty card for the three, so their labels come
  from the two printed cards on p50 (each block's `source:`). Card 1 (07a) carries the five labels; the
  italic E (effectiveness) is set upright. Card 2 prints no key labels: "←PARALLEL-COUNTER-FLOW (EVEN # TUBE
  PASSES)" at the top for 07b, and "←CROSS-FLOW (BOTH FLUIDS UNMIXED)" upside down along the bottom (`turned:`)
  for 07c, which is read with the card turned (`rotate: 180`). The Card Library shows the deck once, as
  thermal-07-1..4 (07a's two sides, then 07b's and 07c's second sides; their first sides are 07a's).
- 08, 09, 11: no title drawn; the book's program title stands.
- LOOK cells: 03, 10: the small diamond-with-arrows mark before the labels (entered as ◇);
  04 E: the star of A* and "sub" are very small.
