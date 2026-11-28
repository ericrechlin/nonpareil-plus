# Home Management (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-homemanage.pdf`, 76 PDF pages,
  SHA-256 `536e1009bab5dcdbd4b879e265d021719c2fc73c13976e33a74dbd04cc32c1f9`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / Home Management".
- Back cover: "Reorder No. 00097-14031 Printed in U.S.A. 00097-90206" (no date or
  revision printed).
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. Where the KEY ENTRY as printed differs
from the ROM's mnemonic for the same code, the entry is kept as printed and a
`# ...` comment after the step says why.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Income Tax Planning - I | 1-7 (5-11) | 200 | 67 | sample problem, page 2 (the three taxes), with tax table data card 2 (married-joint, page 5) keyed in at the card prompt |
| 02 | True Cost of Insurance Policy | 8-11 (12-15) | 70 | 97 | sample problem, page 9 |
| 03 | Automobile Cost/Tire Cost Comparison | 12-18 (16-22) | 185 | 97 | sample problems 1 (cars) and 2 (tires), pages 13-14 (the tire display printed on the 97) |
| 04 | Comparison Shopping | 19-22 (23-26) | 53 | 97 | FAILING: sample problem, page 20: weight and price pass; the book's price/weight 0.468 is 0.0468 (0.69 / 14.75) in DSP 4 (printed error, see notes) |
| 05 | Time & Charges Running Total | 23-26 (27-30) | 79 | 67 | sample problem, page 24 (54 A, 38 B; the running minute and charge, 2.0092 and 3.0130, read from R1 during the run) |
| 06 | Reconcile Checking Account | 27-30 (31-34) | 62 | 67 | sample problem, page 28 |
| 07 | Savings Account Compounded Daily | 31-34 (35-38) | 88 | 97 | sample problem, page 32 (eleven transactions and the total interest) |
| 08 | Accumulated Interest/Remaining Balance | 35-41 (39-45) | 132 | 97 | examples 1 and 2, page 38 |
| 09a | Portfolio Data Card | 48-53 (52-57) | 131 | 97 | sample problem, page 49, then (`load:` 09b) the valuation sample problem, page 43 |
| 09b | Stock Portfolio Valuation | 42-47 (46-51) | 135 | 97 | run by the 09a script (`load:`), sample problem, page 43; no script of its own |
| 10 | True Annual Growth Rate (DCF) of Investment Portfolio | 54-64 (58-68) | 199 | 67 | sample problems (1) and (2), pages 58-59 (three passes each; every rate to the book's hidden digits) |
| 11 | Diet Planning | 65-70 (69-74) | 191 | 97 | sample problem, page 67 |

## Notes

- 01 reads its tax tables from data cards (six cards printed on page 5:
  married-joint, married-separate and individual, cards 1 and 2 each; recorded
  as `# Data card` lines in the listing). A starts by asking for card 1 or 2 in a
  MERGE/PAUSE loop until the card is read. The harness has no data cards: the
  script stops the loop, keys card 2's registers in (R0-R9, S0-S3 through P⇄S)
  and resumes with 2 R/S (digit entry sets flag 3 as a card read does). All the
  example's amounts are on card 2. E runs 30-45 s (the book); the 97 needs more
  than the harness's 30 s, so its hand-written script waits 60 s. Step 181's
  code is printed 51 42 (not an instruction); KEY ENTRY P⇄S and the pair at
  steps 179-180 settle 31 42 (comment on the step). Step 199 "STK" is the 67's PRINT: STACK key legend (ROM PRST):
  the one LOOK note left, standing as printed.
- 04: printed error in the example: the book shows 0.468 for price/weight;
  0.69 / 14.75 = 0.04678, which DSP 4 shows as 0.0468 (and the book's two other
  outputs, 14.75 and 0.69, pass). Kept as printed, failing.
- 05: steps 031-060 are thirty "+" instructions; the form writes the first and
  the last with a line between them ("30 each '+' instructions"): a timing
  loop. The program counts minutes with a pause loop calibrated on a real
  calculator: one emulated minute ends after about 53 s (67) and 56 s (97). The
  scripts read R1 during the second and third minutes.
- 06: steps 031 and 044 are written "h RV" (h R↓, 35 53). The first code of step
  046 has its second digit written over (38 or 32); KEY ENTRY g LBL b settles 32.
- 07: step 017's code reads 35 65 on the faint tape; STO5 and the comment
  "→ R5" settle 35 05.
- 08: the user instructions say "Load side 1 and side 2": 132 steps, one card.
- 09: one table-of-contents entry, "Stock Portfolio Valuation and Data Card",
  two programs on two cards: the valuation program (printed first) and the
  Portfolio Data Card program that writes its data cards. The example runs the
  data card program first (09a: build the portfolio, delete stocks 2 and 4, add
  a stock), then reads the valuation program (09b, `load:`, registers kept) in
  place of writing and reading the data card. The book writes some displays
  in other formats: D's date "10.25 1977" (DSP 2 shows 10.25; the valuation's
  last output shows 10.251977 in DSP 6), "400.06600" for 400.066000, and the
  packed register "200.030250", checked in DSP 6 (DSP 2 shows 200.03). The
  valuation form marks flags 0-3 ON in SET STATUS; flag 0 is the print option
  (E), and the example, with its R/S steps, runs with it off.
- 10: the book writes each rate with its hidden digits in parentheses
  (1.0425(965)); FIX 4 rounds it (1.0426), so the scripts check each in DSP 7
  and return to DSP 4. From power-on E shows 2, 3, then 1 ("Press E until
  1.0000 is displayed"). Each data entry runs briefly: the scripts wait after
  each, or a following key would stop it. Pass 3's pause with 1 + i2/100 is a
  PRTX on the 97.
- 11: the solution writes [f] [A] for "Set for English units"; the user
  instructions (page 68) give f D (flag 2 clear, as at power-on): the script
  keys f D.
- Scripts check only the book's printed outputs; entries with no printed output
  are keyed with a short `wait:` instead.

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 8 (and 9), 02 p. 14, 03 p. 19 (and 20), 04 p. 25, 05 p. 29,
06 p. 33, 07 p. 37, 08 p. 43, 09a p. 54 (and 55), 09b p. 48 (and 49), 10 p. 64 (and 65), 11 p. 72. Programs
01 and 05 are handwritten.

- A program with two cards draws the second on the next page: 03, 09a and 09b repeat the same labels (the
  pages in brackets); 10's second card (p. 65) is blank; 01's second card (p. 9) is "TAX TABLE CARD 1 (or 2)"
  with three lines of tax-table ranges and no key labels. None of them is a block of its own.
- 01 also draws "(FORM 1040) (SCHED. D,G)" and a boxed "STORE" with arrows to OTI, CG and AyrTI; they are
  quoted in a # comment, not placed in a cell. 06 prints its title "Reconcile Checking Account" underlined at
  the top right. 09a's top line "(# Shares E↑ Price R/S)  fE  Print/No Print" is used as its title.
- No LOOK cells. Every program has a drawing.
