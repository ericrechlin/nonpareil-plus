# Portfolio Management/Bonds and Notes (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-pmbonds.pdf`, 76 PDF pages,
  SHA-256 `829fa2e8106fa76226dbef7103498725d425546e4d053453fa92a8b08f318f92`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / Portfolio Management/Bonds and Notes".
- Back cover: "Reorder No. 00097-14010 Printed in U.S.A. 00097-90185" (no date or
  revision printed).
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Stock Portfolio Valuation | 1-6 (5-10) | 135 | 97 | sample problem, page 2, on the data card written by the 02 sample problem (page 8): the 01 script runs 02 (`load:`), writes the card (`data: write`), clears the registers, loads 01 and reads the card (`data: read`) |
| 02 | Portfolio Data Card | 7-12 (11-16) | 131 | 97 | sample problem, page 8 (the card written, cleared and read back with `data:`) |
| 03 | Stock Portfolio Beta Coefficient Analysis | 13-16 (17-20) | 66 | 67 | sample problem, page 14 |
| 04 | True Annual Growth Rate (DCF) of Investment Portfolio | 17-27 (21-31) | 199 | 67 | sample problems (1) and (2), pages 21-22 (three passes each; every rate to the book's hidden digits) |
| 05 | Convertible Bond Portfolio Premium Evaluation | 28-31 (32-35) | 101 | 97 | sample problem, page 29 (E writes the data card: `data: write`) |
| 06 | Yield on Call Option Sales | 32-37 (36-41) | 156 | 97 | sample problem A 1)-3), pages 33-34 |
| 07 | Bond Price and Yield | 38-45 (42-49) | 190 | 97 | examples 1-7, pages 41-42, with 08 (BD-14) loaded where the book enters it (`load:`) |
| 08 | Days Between Dates | 46-51 (50-55) | 149 | 97 | examples 1-3, page 48; also run by the 07 script |
| 09 | Bond Yield to Maturity | 52-56 (56-60) | 217 | 97 | sample problems 1) and 2), page 53 |
| 10 | Interest at Maturity/Discounted Securities | 57-62 (61-66) | 164 | 97 | examples 1-4, page 59 |
| 11 | U.S. Treasury Bill Valuation | 63-66 (67-70) | 83 | 97 | sample problems a)-c), page 64 |
| 12 | Convertible Security Analysis | 67-70 (71-74) | 95 | 97 | sample problems I and II, page 68 (one R/S more than the book in II; see notes) |

## Notes

- 01, 02: the same two programs (step for step) as Home Management program 9
  (`homemanage/97/09b`, `09a`), printed here as two table-of-contents entries.
  Program 1's sample data card is the one program 2's sample builds (stocks 2
  and 4 sold, 200 at 30-1/4 added in register 2). W/DATA asks for two sides
  (S9 holds the date, so the secondary registers are not empty): the scripts
  insert two blank cards and read both sides back. The scripts are hand-written
  for each model (W/DATA is f 0 on the 97, f ENTER on the 67; CL REG and P⇄S
  differ). The book writes some displays in other formats: D's date
  "10.25 1977" (DSP 2 shows 10.25; 01's last output shows 10.251977 in DSP 6),
  "400.06600" for 400.066000, "1.5" for 1.50, and the packed register
  "200.030250", checked in DSP 6 (DSP 2 shows 200.03). The 01 form marks flags
  0-3 ON in SET STATUS; flag 0 is the print option (E), and the example, with
  its R/S steps, runs with it off.
- 03: products are packed two per register (R2-R24), so at most 46 stocks; the
  47th stops with Error at g SIN⁻¹ (step 028), as designed.
- 04: the same program as Home Management program 10 (step for step). The book
  writes each rate with hidden digits in parentheses (1.0425(965)): checked in
  DSP 7. From power-on E shows 2, 3, then 1 ("Press E until 1.0000 is
  displayed"). The form writes "STO −" (steps 041, 044, 090, 102) with a long
  minus; transcribed with "-" (the checker's STO− spelling rule matches only
  the ASCII hyphen).
- 05: the conversion factors and weights live on side 2 of the program card; E
  initializes and writes them (one side: f a has cleared the secondary
  registers). After the card the book shows 0.00; C has left DSP 1, so the
  display is 0.0 (checked as 0.0). B's premium shows DSP 0 at 100 and over
  (the book's 123).
- 06: commissions are keyed from the keyboard (1.2 % 44.5 +): the 97 script
  uses %, the hand-written 67 script f 0. f d (breakeven) sets flag 2 and leaves
  it set; the book's margin yield if exercised (64.87) is computed with it set,
  as in the book's sequence.
- 07, 08: the book's programs BD-15 and BD-14; the 07 examples alternate "Enter
  program BD-14 / BD-15", scripted as `load:` (registers kept, as when the
  other program card is read). 08 leaves R0 = -PER for 07.
- 09: SET STATUS FIX 3. D ends in DSP 2, so the current yield shows 6.25 where
  the book writes 6.250; the script checks D's display, then the same value in
  DSP 3 (the book's digits), leaving DSP 3 for the next entries as the book's
  20.660 and 100.000 show.
- 11: label C occurs twice, as printed (steps 063 and 065): the first C stops at
  063 with the bid, the second finds the label after it and averages the bid
  and ask. The book's table also lists each due date's day of the year (135,
  79, 15), which is not displayed; A's day of the year and B's days are checked.
  Total values are written without "$" and commas.
- 12: SET STATUS is not marked on the form. For a preferred stock (flag 1
  clear) the program still stops at step 035 after the anticipated common
  price (no parity price), showing 29.74 again; the book's keystrokes for
  problem II omit that R/S, the script presses it. The book writes the
  incremental payout of problem I as "25" (display 25.00).
- 09 step 076: the faint code is read 00 (KEY ENTRY 0; the "30 +" of a borrowed
  month); comment on the step.

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p7 (again p8), 02 p13 (again p14), 03 p19,
04 p27 (p28 is a second, empty card), 05 p34, 06 p39, 07 p47, 08 p53, 09 p58, 10 p64, 11 p69, 12 p73.
Every program draws a card. The detector also lists p30 for 04; that is a program listing, not a drawing.

- 01, 02: the card is drawn twice with the same labels; the first drawing is transcribed.
- 01, 02, 05, 06, 11: no title is drawn on 01, 02, 11 (the book's program title stands); the line above
  the labels of 01 and 02 is put in the f row.
- Names set in two lines of one size (02, 03, 09, 11, 06 C) are joined in one cell.
- 03 is handwritten, a box enclosing keys B-D. 10: the two-line title is joined.
- LOOK cells: 04 B n ("LUMP SUM", smudged M's), 10 D/E (the diamond mark with arrows before YLD and
  PRICE, entered as ◇), 12 A n ("Pb,1": 1 or l).
