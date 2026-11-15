# HP-37E & HP-38E/38C Marketing and Forecasting Applications: check against the printed book

> Since this report: the emulated-38E faults described here (i with a payment, g ŷ,r, the key after IRR, RCL after √x in a running program) were the emulation of the 38E's ROM bank select, fixed in the emulator (doc/native/upstream-notes/spice-38e-bank-select.md). Every check that was commented out as "# FAILS" for them was restored and passes; none is disabled.

> Since this report: `01 Simple Moving Average 1-book.txt` restores HP's steps 36 (÷) and 38 (STO .2, per the note on page 7); it has no script (no published example).

Book: HP-37E & HP-38E/38C Marketing and Forecasting Applications, 00038-90049 (May 1979),
https://literature.hpcalc.org/community/hp37e38e38c-marketing-en.pdf (72 PDF pages, SHA-256
`f49804aa9f5c715300c019eaf100193a0281380b0f3e8e84cb4341e41af737c5`). PDF page = book page + 2. Listings
`hp38e-marketing/*.txt` were not modified. Every listing and example was read from the page images.

Runner: temp copy of the whole folder: 17/17 listings loaded and verified, 236/236 active checks PASS, no
FAIL; 7 checks commented out as `# FAILS:` (below).

Key notes:
- f ALL = `f CLx`; f CLEAR Σ = `f x<>y`; f Σ+ = `f R/S`; g x̄ = `g 0`.
- f IRR = `f FV`; f NPV = `f PV`; g GTO nn = `g 7 n n`.
- Where the book keys two program keys in a row (R/S R/S, R/S ÷, R/S ×, R/S g GTO), a `wait:` lets the
  program stop first, because a key pressed while it runs stops it. Intermediate displays the book does not
  print are not checked.
- Keystroke-only examples that do not use the program are not transcribed.
- Display values are compared exactly as printed. The 38E itself shows small numbers in full: Gompertz
  a = 0.004; on the 38C, NPV = 0.00001.

**Emulator findings.** On the emulated 38E: (a) g ŷ,r (25 2) returns 0.00 and drops r (data (1,1), (3,2),
(5,3), `4 g 2`: 0.00 on the 38E, 7.00 on the 38C); (b) after IRR the next key is ignored (the first `f PV`
leaves 15.27 and PV stays 0; a second `f PV` gives 0.00001). With the `# FAILS:` lines enabled, all 242
checks pass on the emulated 38C.

## 01 Simple Moving Average 1 (12-element program)
- Listing: p.6 (PDF 8); note and instructions p.7 (PDF 9).
- Listing vs book: two differences.
  - Step 36: book `71` (÷), ours `51` (+). The book is right (the average is sum ÷ m; the 3-element version
    on p.8 has ÷ at step 09). This is an error in Teenix's dump.
  - Step 38: book `21 m*` (STO m, a placeholder the user sets per the note on p.7), ours `21 0`.
  - Steps 01-35, 37 and 39 are identical.
- No script. There is no published example for this program as listed, and the listing as dumped cannot
  give the averages.

## 01 Simple Moving Average 2 (3-element version)
- Listing and Example 2: p.8 (PDF 10); data from Example 1 on p.4.
- Listing vs book: steps 01-12 identical (12 `25 7 01` is part of the program).
- Checks: PASS 9/9 (0.00, 3.00, 211,570.00, 112,550.00, 190,060.00, 171,393.33, 144,790.00, 207,440.00,
  234,460.00).

## 02 Season Variation 1 and 02 Season Variation 2 (quarterly, centered 4-point)
- Listing: p.10 (PDF 12). Instructions pp.10-11. Example 1: pp.11-12 (PDF 13-14).
- The two listings are identical apart from title and member name.
- Listing vs book (each): steps 01-25 identical (25 `25 7 01` is part of the program).
- Checks: PASS 38/38 each. These are the 22 program outputs from 440.75 to 83.24, plus the book's averaging
  of the seasonal variations: 99.41, 82.56, 106.16 and 111.29, with the intermediate 1.00 / 2.00 /
  carried-over displays.

## 02 Season Variation 3 (monthly, centered 12-month)
- Listing: p.13 (PDF 15); registers and instructions p.14 (PDF 16).
- Listing vs book: steps 01-49 identical.
- No script: the book gives no example for the monthly program.

## 03 Exponential Curve
- Listing and instructions: p.17 (PDF 19). Example: p.18 (PDF 20); data from p.16.
- Listing vs book: steps 01-27 identical.
- Checks: PASS 7/7 (data entry: 0.00, 1.00 ... 6.00). The other six (0.95, 29.32, 0.18, 0.20, 105.86,
  127.17) are `# FAILS:` because of the emulated 38E's g ŷ,r. All six pass on the 38C.

## 04 Gompertz Curve
- Listing: pp.19-20 (PDF 21-22). Instructions and data: p.21 (PDF 23). Example 1: p.22 (PDF 24).
- Listing vs book: steps 01-71 identical.
- Checks: PASS 17/17, including a = 0.004 (the 38E shows it so), b = 0.65, c = 373.92, 349.09, 363.36,
  373.92 and 202.60.

## 05 Forecasting (Forecasting With Exponential Smoothing)
- Listing: p.24 (PDF 26). Instructions p.25. Example: pp.26-27 (PDF 28-29).
- Listing vs book: steps 01-42 identical (the book prints no step after 42).
- Checks: PASS 37/37. They cover:
  - α = .5: 0.00, 1.00, 0.50, 0.50, 22.00, 0.00, 23.00, 23.25, 25.25, 23.69, 27.13, 25.95, then 23.61,
    0.50, 25.11, 0.42, 25.95.
  - The book's table on p.26, keyed with the same procedure: cumulative errors 25.14 (α .1), 17.01 (α .25)
    and 18.03 (α .2); for α .25 also S = 24.28, T = 0.34, D̂ = 25.64.
  - Forecasting on p.27: 0.00, 1.00, 0.75, 0.75, 24.28, 0.34, 25.64, 0.36, 26.16, 25.80, 0.25, 24.71,
    0.36, 26.16.

## 06 Breakeven Analysis
- Listing: p.30 (PDF 32). Instructions p.31. Example 2: p.32 (PDF 34).
- Listing vs book: steps 01-22 identical; book 23 `25 7 00` is trailing filler only.
- Checks: PASS 8/8 (35,000.00, 8.25, 12.50, 0.00, 8,235.29, 14.00, 10,000.00, 22,500.00).

## 07 Operating Leverage
- Listing and Example 2: p.34 (PDF 36).
- Listing vs book: steps 01-09 identical; book 10 `25 7 00` is trailing filler only.
- Checks: PASS 5/5 (35,000.00, 8.25, 12.50, 11.77, 1.70).

## 08 Profit and Loss
- Listing: pp.35-36 (PDF 37-38). Instructions pp.36-37. Example and follow-ups: pp.37-38 (PDF 39-40).
- Listing vs book: steps 01-46 identical; book 47 `25 7 00` is trailing filler only.
- Checks: PASS 20/20 (100.00, 0.52, 11.98, 35.00, 2.50, 32.00, 67.90, 18.67, 3.25, 58.26, 13.66, 0.00,
  58.26, 58.26, 20.00, 11.00, 16.93, 16.93, 7.79, 2.30).

## 09 Markup and Margin
- Listing and instructions: p.41 (PDF 43). Example: p.42 (PDF 44).
- Listing vs book: steps 01-13 identical.
- Checks: PASS 5/5 (38.00, 26.60, 42.86, 26.60, 39.90).

## 10 List and Net Prices
- Listing: p.44 (PDF 46). Example: p.45 (PDF 47).
- Listing vs book: steps 01-15 identical; book 16 `25 7 00` is trailing filler only.
- Checks: PASS 7/7 (1.00, 0.52, 0.95, 1.45, 10.51, 0.89, 1.66).

## 11 Learning Curve
- Listing: p.47 (PDF 49). Instructions and Example 2: p.48 (PDF 50).
- Listing vs book: steps 01-48 identical; book 49 `25 7 00` is trailing filler only.
- Checks: PASS 6/6 (875.00, 395.00, 0.89, 299.14, 1,000.00, 280.00).

## 12 Queuing and Waiting
- Listing: pp.52-53 (PDF 54-55). Example 3: p.54 (PDF 56).
- Listing vs book: steps 01-63 identical. Step 06 is printed as g x≤y; the key cap shows x<y; code `25 5`
  in both.
- Checks: PASS 12/12 (0.00, 3.00, 1.20, 0.50, 2.40, 2.16, 0.06, 0.65, 2.59, 4.99, 4.16, 0.36).

## 13 Cash Flow Loader
- Listing: pp.55-56 (PDF 57-58). Instructions pp.56-57. Example: pp.57-58 (PDF 59-60).
- Listing vs book: steps 01-35 identical.
- Checks: PASS 16/16 (-50,000.00, 1.00 ... 5.00, IRR 15.27, 7,000.00, `3.`, 5.00, 5.00, 4.00, 3.00, final
  5.00, new IRR 15.69).
  - IRR runs for more than 30 emulated seconds, so each IRR check has `wait: 180`.
  - The review's paused values (including the book's "5000.00", printed without a comma) cannot be checked.
  - The book prints "etc." for the remaining review steps. Per instruction 9, R/S is pressed twice more,
    with waits and no checks (the stops at 2.00 and 1.00 are not printed), until the final 5.00.
  - NPV 0.00001 is `# FAILS:` (38E ignores the first key after IRR; the 38C shows 0.00001).

## 14 Percentage Tabulator
- Listing and instructions: p.59 (PDF 61). Example: p.60 (PDF 62).
- Listing vs book: steps 01-10 identical.
- Checks: PASS 11/11 (0.00, 1.00 ... 4.00, 50.00, 40.00, 30.00, 20.00, 10.00, 100.00).

## First-run failures
- 03: the results after `g GTO 06 R/S` were wrong (4.51, 0.001, Error 7 ...). Traced to g ŷ,r on the 38E
  with hand-keyed data; the 38C passes all six.
- 13: the IRR check failed without a wait (still running at 30 s), and the `f PV` pressed during the run
  interrupted the IRR. Fixed with `wait: 180`. NPV is then the 38E's ignored-key problem, left as
  `# FAILS:`.
