# Reliability/QA (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-reliability.pdf`, 56 PDF pages,
  SHA-256 `532b6cbbcd1b68219c1418d845d8630991579884a4243fc7e7c992da2f9ddec4`.
- Title as printed (cover): "HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions Reliability/QA";
  back cover: "RELIABILITY/QUALITY ASSURANCE".
- Back cover (PDF page 56): "Reorder No. 00097-14030 Printed in U.S.A. 00097-90205 Revision C 10-78".
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a "97 Program Listing I" form carrying an HP-97 printer tape:
the KEY ENTRY column is the printer's mnemonic, so the listings are in `97/`
and the `67/` listings are generated twins. Each program fits on one card side.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Reliability: Intra-Class Correlation | 1-4 (5-8) | 73 | 97 | sample problem, page 2 |
| 02 | Specification Compliance from Limits and Regression Analysis | 5-8 (9-12) | 90 | 97 | sample problem, page 6 (table rows 0-1, X at L and U, 90% limits) |
| 03 | Parameter Estimation (Exponential Distribution) | 9-12 (13-16) | 89 | 97 | sample problems 1-2, page 10 |
| 04 | Lower Limit of Reliability - Binomial Distribution | 13-16 (17-20) | 88 | 97 | sample problems A-C, page 14 |
| 05 | Reliability and Probability of Failure of Series and Parallel Systems | 17-20 (21-24) | 62 | 97 | sample problem, page 18 |
| 06 | MIL-STD-883 Calculated Leak Rate | 21-24 (25-28) | 66 | 97 | sample problem, page 22 |
| 07 | MLE: θ̂ from Hazard Rate | 25-29 (29-33) | 52 | 97 | sample problem, pages 26-27 |
| 08 | MLE: θ̂ by Least Square Method | 30-37 (34-41) | 38 | 97 | FAILING: sample problem, pages 33-35, passes except the book's "6.00" for t1 after B has set DSP 4 (shown 6.0000) |
| 09 | Systems Reliability - Series and Parallel with Same Failure Rate | 38-42 (42-46) | 45 | 97 | sample problem, pages 39-40 |
| 10 | Systems Reliability - Series and Parallel with Different Failure Rate | 43-47 (47-51) | 37 | 97 | FAILING: sample problem, pages 44-45, passes except the book's "1.00" after DSP 6, 1000 A (shown 1.000000) |

## Notes

- 67 scripts. Where the example keys differ between the models (f CL REG is
  `f 2` on the 97 and `f EEX` on the 67; SF/CF; SCI; a keyboard RTN is `h RTN`
  on the 67), the `67/` script is hand-written: 01, 02, 06, 07, 08, 10.
- 02: steps 074-081 (LBL 2, the 95% limit) key 21.645 and steps 082-090
  (LBL 3, 99%) key 32.3237, as printed; the one-sided normal z values are
  1.645 and 2.3263 (LBL 1 keys 1.2817 for 90%): the leading digit repeats the
  label number. Kept as printed (comments on steps 075 and 083, and a `# Note:`);
  GTO 2 and GTO 3 give wrong limits. The example uses GTO 1 only. Yu90 is
  printed "74.S7" (smudged 8); the program shows 74.87.
- 03: label E occurs twice (step 033, the subroutine GSB E calls; step 083, the
  E key for case 2); the label search runs forward, so E is pressed after D.
- 04: the iteration runs for several seconds; the scripts `wait: 60` before
  each check. Case C is checked in DSP 4 (the book: "four decimal places").
- 07, 08: the solutions start with RTN and f REG (clear registers).
- 08: B (step 021) sets DSP 4; the book shows t1 as "6.00" after `6 D` but
  t2-t10 as 22.0000 ... 251.0000, so "6.00" is a printed error. Kept, failing.
  The tenth time (R = 0, ln 0) is keyed with D only, as the book says, before E.
- 09: SCI 9 fills the display, so the book's "4.000000000  -06" shows as
  `4.000000000-06`; the displays while each lambda is keyed in are not checked.
- 10: the keystroke page keys DSP 6 before `1000 A` and shows "1.00"; the display
  is 1.000000 (the User Instructions' 1.00 is in FIX 2). Kept, failing.

No KEY ENTRY (LOOK) notes: every printed mnemonic matches the ROM's.

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p7, 02 p11, 03 p15, 04 p19, 05 p23, 06 p27,
07 p32, 08 p40, 09 p45, 10 p50. Every program draws a card.

- 01, 05, 06: the card is a small picture at the top of the User Instructions page (side 1 with its keys
  boxed, side 2 blank beside it) that the page detector misses; they were found by looking at the pages.
- 09: each of C, D, E names two keys' results side by side under one word ("Unit", "Series", "Parallel");
  the word is in the f row and the two names in the n row, separated by two spaces.
- 08: the title has two spaces after "MLE:" as drawn.
- LOOK cell: 09 E n (a small prime/flag mark before the "sy" of Q_{sy} and R_{sy}).
