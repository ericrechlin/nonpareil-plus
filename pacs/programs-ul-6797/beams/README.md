# Beams and Columns (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-beams.pdf`, 68 PDF pages,
  SHA-256 `a8883a6af4edebb1a4f3ac3e1ee39ae2e4fb166b38490e997f639ba98353fc5c`.
- Title as printed (cover): "Users' Library Solutions / Beams and Columns"
  (back cover: "BEAMS & COLUMNS").
- Back cover: "Reorder No. 00097-14027 Printed in U.S.A. 00097-90202 Revision B 11-77".
- Book page N is PDF page N + 6. Table of contents on PDF pages 4-5.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. Where the KEY ENTRY as printed differs
from the ROM's mnemonic for the same code, the entry is kept as printed and a
`# ...` comment after the step says why (see the LOOK notes below).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Compressive Buckling | 1-4 (7-10) | 81 | 97 | examples 1-2, page 2 |
| 02 | Eccentrically Loaded Columns | 5-9 (11-15) | 72 | 97 | example, page 7 |
| 03 | Reinforced Concrete Beams | 10-17 (16-23) | 223 | 97 | examples 1-3, pages 12-14 |
| 04 | Concrete Beam Deflection | 18-22 (24-28) | 134 | 97 | sample problem, page 19 (display, and the PREG tape on the 97) |
| 05 | Torsion-Concentrated Load-Steel Beams (Wide Flange) | 23-27 (29-33) | 185 | 67 | sample problem, page 24 |
| 06 | Torsion-Uniform Load-Steel Beams (Wide Flange) | 28-32 (34-38) | 224 | 67 | sample problem, page 29 |
| 07 | A.I.S.C. Steel Column Formula | 33-39 (39-45) | 137 | 97 | sample problems 1-2, pages 36-37 |
| 08a | Concrete Columns Ultimate Strength Design (card 1) | 40-47 (46-53) | 213 | 67 | examples 1-2, page 43, both cards: the 08a script loads card 2 at D's pause loop (and card 1 again for example 2) |
| 08b | Concrete Columns Ultimate Strength Design (card 2) | 40-49 (46-49, 54-55) | 224 | 67 | run by the 08a script (`load:`), no script of its own |
| 09 | Column Strength | 50-54 (56-60) | 146 | 67 | sample problem, page 51 |
| 10 | Beam on Elastic Foundation with Point Load-Any Location | 55-59 (61-65) | 222 | 67 | sample problem, page 56 |

## Notes

- Display formats. The scripts compare the display in the program's mode: the
  book's "x 10^n" values in ENG 3 (01, 03, 07) are written as the ENG display
  (2.249 x 10^5 is `224.9 03`), and loosely written FIX 2 values as shown
  ("70.2" is `70.20`, ".30" is `0.30`). Each script comments its reformatting.
- 01: example 1 prints the zero after E as "0.00", example 2 as
  "0.000 x 10^0"; both are the ENG 3 zero `0.000 00`.
- 03: the "flashing" results are a PSE loop; the scripts let it run, halt it
  with R/S (`stop:`) and check the halted display. Example 3 starts, like
  example 1, with flag 0 clear, but example 2 leaves it set: the script keys
  one extra `f A` before example 3.
- 04: the form's SET STATUS is blank; the book's tape is in FIX 3, so the
  script keys FIX 3. The tape's 0/8 and 5/6 print alike in the scan; D
  (200.331) and I (0.621) are read from the program's output, which also gives
  the book's 1.087 (= 0.621 + 0.466). The 97 script runs in MAN print mode and
  checks the PREG tape; the 67 script waits for the register display to end.
- 05, 06: the book's `h x≷y` and `f D⇄R` are keyed `h 7` and `f 2` on the 67
  (R→D, radians to degrees), `x≷y` and `f I` on the 97 (hand-written scripts).
- 06: three steps print a KEY ENTRY that disagrees with the KEY CODE: 175
  "STO A" 33 12 (STO B), 205 "RCL 0" 34 02 (RCL 2), 207 "STO B" 34 12 (RCL B).
  The codes are right by the program's logic (comments on the steps), and the
  sample problem passes with them. Step 078 is written "STO x 01".
- 09, 10: the 67's key legends `ST I`, `RC I`, `DSZ` (and 10's typed `h ↓`
  for R↓ and `↑` for ENTER↑) are kept as printed; the checker's spelling rules
  do not map them to the 97 mnemonics, so they show as LOOK notes.
- 08: a two-card program. As the book says, card 2 is read during the pause
  loop that ends D; the 08a script halts the loop (`stop: R/S`), loads card 2
  (`load:`, registers kept) and runs it from its step 001 with R/S, then reads
  card 1 again for example 2. The 97 script also checks the printed e_b, M_b,
  P_b, 0, 0, Pu and e, Mu, Pu; on the 67 those show in f -x- pauses, and only the
  value left at each stop is checked. Example 1's Pu reads 658,197.39 (the
  second digit is a flat-topped 5: Mu / Pu = 4.84 = e). Card 2 prints `g LBL a`
  and `g LBL d` three times each (forward label search), and two "h↓" (R↓)
  entries, as written. Each `load:` line is followed by a blank line: without
  it the harness (tests/program_loader.c) joins the repeated model line to the
  next script line ("model: 67keys: R/S") and the script fails.
- 10: there is no LBL 3; GTO 3 is the program's "Error message" (labels table).

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 9, 14, 21, 26, 31, 36, 41, 50, 51, 58, 63; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 11 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 01: a small black triangle is drawn above each of the last four labels.
- 03: the sign before each label is a small arrow with a diamond; read as →.
- 05: hand lettering; the second label reads C_{w}↑J↑d↑w.
- 06: hand lettering; the second label reads C_{w}↑J↑d↑w.
- 08a: hand lettering.
- 09: a dense hand-lettered card: the cells of the two edge-condition keys carry two or three lines, the
