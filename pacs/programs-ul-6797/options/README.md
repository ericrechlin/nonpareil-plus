# Options/Technical Stock Analysis (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-options.pdf`, 64 PDF pages,
  SHA-256 `6d58ad1a80507732fd11250fbaf71ae8ce26fc4c8ed22545beb7d2035319ac3c`.
- Title as printed (cover): "HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions / Options/Technical Stock Analysis".
- Back cover: "Reorder No. 00097-14009 Printed in U.S.A. 00097-90184 Revision B 11-77".
- Book page N is PDF page N + 4. Table of contents on PDF page 4 (book page ii).

Eleven programs. 01, 04-07, 09 and 10 are printed HP-97 tapes on "97 Program Listing"
forms; 11 is a typed "97 Program Listing" with HP-97 codes; 02 (hand-written), 03 (typed)
and 08 (hand-written) are "67 Program Listing" forms with HP-67 codes. The other model's
listing is the generated twin. Every program has a worked example; none is formula-settled
and none uses two cards.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Put & Call Option Fair Values (Black-Scholes) | 1-5 (5-9) | 185 | 97 | FAILING: sample problems A-D, page 2, pass except the put in sixteenths (book "3 1/16", both show 2.02: printed error, see notes) |
| 02 | Call Option Evaluation | 6-10 (10-14) | 206 | 67 | FAILING: sample problem a)-d), page 7, pass except c) (book 7.65, both show 7.60, see notes) |
| 03 | Routines for Option Writers | 11-16 (15-20) | 214 | 67 | FAILING: sample problem 1)-10), page 13, pass except the display after f b (book 128.95, both show 111.05, see notes); 97 script hand-written (checks the tape) |
| 04 | Empirical CBOE Call Pricing | 17-21 (21-25) | 116 | 97 | sample problem a)-c), page 18 |
| 05 | Warrant & Option Hedging | 22-26 (26-30) | 151 | 97 | sample problem, page 23 (including the "Error" upper break-even) |
| 06 | Bull Spread Option Strategy | 27-31 (31-35) | 69 | 97 | sample problems I and II, page 28 |
| 07 | Butterfly Options | 32-35 (36-39) | 98 | 97 | sample problem, page 33 |
| 08 | Stock Price 30-Week Moving Average with Data Storage | 36-40 (40-44) | 112 | 67 | sample problem, page 37 (53 weeks of the 1976 DJIA, 24 averages) |
| 09 | Exponential Smoothing | 41-44 (45-48) | 85 | 97 | sample problem, page 42 (B, C, f C, D, E for 1971-1976) |
| 10 | Multiple Linear Regression | 45-50 (49-54) | 213 | 97 | Example 1, page 47 |
| 11 | Curve Fitting, Selecting Best Function | 51-55 (55-59) | 224 | 97 | sample problem (a)-(d), page 52; scripts hand-written for each model (97 checks the tape) |

## Notes

- 01: the book converts the put value 2.14 to sixteenths as "3 1/16"; f C turns 2.14 into
  2 + 0.14 x 16 = 2 2/16 (shown 2.02), the same conversion that gives 1 2/16 for the call's
  1.14 (and 2.14 is right by put-call parity: 1.14 + 65 e^(-0.0465 x 0.249) - 63.25). Kept as
  printed (failing); a printed error.
- 02: the implied volatility search (E) runs longer than a check waits; the scripts `wait:`.
  In c) the book's 7.65 is the time slope at the unrounded implied volatility 0.2617 that E
  leaves in X; the solution keys 0.26 into R6 for b), and with 0.26 both calculators show 7.60
  (the exact Black-Scholes slope is 7.603). Kept as printed (failing). Step 181's KEY CODE is
  printed 81 (÷); KEY ENTRY "." and the constant .4362 settle 83 (comment on the step).
  Label 0 appears twice (steps 015, 078), as printed.
- 03: f b shows the high break-even (128.95) and the maximum profit point (120) with PRINTx and
  ends on the low break-even, 111.05 (stock - premium), in the order of its label "H","M",L; the
  book's example lists "$111.05","$120", $128.95. Both calculators end on 111.05, which is the
  book's own value for the low point; the expected display is kept as printed (failing). The 97
  script checks the three printed lines in the program's order. The register table writes "99"
  for A, which the program overwrites (no example reads it).
- 05, 06: an infinite break-even shows Error, cleared with CLX as the book says.
- 06: labels A and B appear three times and D, E twice; each key press finds the next one.
- 07: the User Instructions give D for the maximum loss; the program's label is B, as the
  Solution keys it (Note in the listing). Step 005 (STO5) and step 032 (*LBLB) are faint and
  settled by the program's logic and the Solution (comments on the steps).
- 08: the book set DSP 0 for its example; the script keys DSP 0, so the display is the integer
  with a trailing point (976.). Weeks 1-29 show 0 (User Instructions note 2: "0.00 is
  displayed"; the book's table has "--"). The data card (f P⇄S, f W/DATA) is not needed: f e
  stores the constants and the data are keyed.
- 09: E after the first value is "-" in the book (no prior forecast) and is not checked.
- 10: each B runs a few seconds; the script waits between data points.
- 11: labels 1-4 appear twice, as printed (fit routines 041-130, evaluation routines 199-224,
  found by the forward label search). Step 003's KEY CODE is typed "16 63" without the minus;
  KEY ENTRY LSTX settles 16 -63 (comment). The book gives the COD and part (c) with three
  decimals (1.000, 5.000, 0.990, 0.978) and the projections of (d) with two (5.77, 4.40); the
  scripts key DSP 3 / DSP 2 so each value is compared as printed. The last projection's key is
  printed "(B)" (bold, as if typed over); E is keyed (User Instructions step 7). After B the
  display is b; for these points N, a and b are all 1 (the book's "(B) -> 1" is N).

LOOK notes (the KEY ENTRY spelling differs from the ROM's printer mnemonic; each has a comment
on its step and stands as printed):

- 03 steps 003, 174: "h x-y" (X⇄Y, the typed form's spelling); 069: "f x > o" (X>0?).
- 11 steps 002, 013: "Σ" (Σ+).

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p7, 02 p12, 03 p18, 04 p23, 05 p28, 06 p33,
07 p38, 08 p42, 09 p47, 10 p52, 11 p57; every program draws one card.

- 02: the title is handwritten with a key of its six storage registers ("1 = OPTION #, 2 = i, 3 = t,
  4 = STRIKE $, 5 = STOCK $, 6 = VOLITILITY", spelt so); the card carries only BLACK-SCHOLES.
- 04: no title is drawn; the book's program title stands.
- 05, 06, 07: the card is drawn empty. 06 and 07 print a title; 05 prints none (the book's title stands).
  Their labels are worked out from the User Instructions table (keys, inputs, outputs) and the listing; each
  block's `source:` names the page. 05's A is ↑ after Days and Div. (the table's first two steps); 07's B is
  unlabeled (the instructions never press it).
- 08: "Initialize" is drawn above "Reset" in E at one size; it is transcribed as f over n.
- No LOOK cells.
