# HP-25 Applications Programs AP12-AP22: check against the printed book

Book: HP-25 Applications Programs 00025-90011 Rev. E 7/76 (PDF page = book page + 4).
Listings: pacs/programs-teenix/hp25-applications/HP25-APnn.txt (not modified).
Runner: np-program-loader-test on a fresh temp dir holding only HP25-APnn.txt + HP25-APnn.script.
Every run: listing loaded and verified, all script checks PASS (the tool's generic
"only 1 handbook programs found" line is the unrelated generic check and was ignored).

Keystroke notes common to all scripts: f PRGM (RUN mode, back to step 00) is written `f #32`
(= 14 32); f FIX n is `f #11 n`; g ->H is `g 0` (15 00); f TAN `f 6`, f LN `f 7`.
`wait: 1` after each check lets a just-stopped program settle before the next key.
Where the book gives only the problem and the answers (Finance chapter), the keystrokes follow the
book's user-instruction table on the same page; that is stated in each script's source line.

## AP12 Payment, Present Value, Number of Periods
- Listing: book p.37 (PDF 41). Example: book p.38 (PDF 42).
- Listing comparison: steps 01-41 identical. Book step 42 = GTO 00 (13 00) is not in our listing (end-of-program, fine).
- Script: PASS 3/3 (96.10, 3811.43, 21.86). Monthly i keyed as .095 ENTER 12 / as the book says.

## AP13 Interest Rate
- Listing: book p.39 (PDF 43). Example: book p.40 (PDF 44).
- Listing comparison: steps 01-45 identical; book 46 GTO 00 not in our listing.
- Script: PASS 1/1. Book prints only the annual rate 15.01%; the script keys the instructions'
  EEX 2 x (i in %) and then 12 x for the annual rate => 15.01. `wait: 60` lets the Newton
  iteration finish before EEX (keys pressed while it runs would stop it). Monthly i itself not printed, not checked.

## AP14 Compound Amount
- Listing: book p.41 (PDF 45). Examples: book p.42, solutions p.43 (PDF 46-47).
- Listing comparison: steps 01-45 identical; book 46 GTO 00 not in our listing.
- Script: PASS 6/6 (7.27; 0.02 and 8.19; 2255.02; 2513.08; 1062.22).
  Example 2 prints ".0205 quarterly = 8.19% annually": the FIX 2 display shows 0.02 (the rounding of
  .0205; the book has no format key for it), then 4 x EEX 2 x => 8.19 checks the printed annual figure.

## AP15 Periodic Savings: Payment, Future Value, Number of Periods
- Listing: book p.44 (PDF 48). Examples: book p.45 (PDF 49).
- Listing comparison: steps 01-44 identical; book 45 GTO 00 not in our listing.
- Script: PASS 4/4 (29.62 and /4 => 7.40; 93.82; 5929.92).
- Unusual: our listing's title says "Payment, Present Value, Number of Periods"; the book's title is
  "PERIODIC SAVINGS / PAYMENT, FUTURE VALUE, NUMBER OF PERIODS" (title text only; the program computes FV).

## AP16 Discounted Cash Flow: Net Present Value, Internal Rate of Return
- Listing + instructions: book p.47 (PDF 51). Example: book p.48 (PDF 52).
- Listing comparison: steps 01-23 identical (program ends at 23 GTO 09).
- Script: PASS 5/5 (NPV1..NPV5 = -122727.27, -100991.74, -63426.00, -25450.45, 2615.20).
  The paused k value is transient and not checked.
- Unusual: our listing's title is truncated ("Discounted Cash Flow: Net Present Value,"), missing "Internal Rate of Return".

## AP17 Calendar: Day of the Week, Days Between Two Dates
- Listing: book p.49 (PDF 53). Examples: book p.50 (PDF 54).
- Listing comparison: steps 01-45 identical; book 46 GTO 00 not in our listing.
- Script: PASS 2/2. Ex.1 July 4, 1776: N computed, then the book's "add 2 days" (rule for
  1700-03-01..1800-02-28 on p.49) as 2 + before the final R/S => 4.00 (book "Thursday (4)").
  Ex.2: 9872.00 (book 9872.). N values are not printed and not checked; `wait: 15` after each
  N computation lets the program stop at step 40 first.

## AP18 Moon Landing Simulator
- Listing: book p.53 (PDF 57). Example: book p.54 (PDF 58).
- Listing comparison: steps 01-45 identical; book 46 GTO 00 not in our listing.
- Script: PASS 19/19 (3 initialization outputs from the instruction table: 500.00, -50.00, 120.00;
  then the whole printed game -50.0500 ... -25.). Deterministic.

## AP19 Nimb
- Listing: book p.55 (PDF 59). Example: book p.56 (PDF 60).
- Listing comparison: steps 01-48 identical. Book step 49 = GTO 00 (13 00) is not in our listing; a
  cleared HP-25 step holds 13 00 anyway, so it is equivalent.
- Script: PASS 8/8 (-15., 12., -9., 7., -5., 2., -1., 55178.). Deterministic game. The losing
  branch (FIX 1, 3507.1) is not exercised by the book's example.

## AP20 Teach Arithmetic
- Listing: book p.58 (PDF 62). Example: book p.59 (PDF 63).
- Listing comparison: steps 01-47 identical (program ends at 47 GTO 27).
- Script: PASS 6/6 (6.01, 8.03, -8.03, 3.11, 9.00, 2.05). Pseudo-random but fully determined by
  the seed 0.725, so transcribed as printed (Max, seed and f FIX 2 keyed per instruction steps 2-4).

## AP21 Course Planning: Great Circle Plotting
- Listing: book p.63 (PDF 67). Example: book p.67 (PDF 71), shared with AP22.
- Listing comparison: steps 01-24 identical; book 25 GTO 00 not in our listing.
- Script: PASS 2/2 (47.4606, 47.3610), keystrokes exactly as printed.

## AP22 Course Planning: Rhumbline Navigation
- Listing: book p.66 (PDF 70, checked again at 200 dpi). Example: book p.68 (PDF 72).
- Listing comparison: steps 01-49 identical.
- Script: PASS 6/6 (292.67/1549.38, 269.53/1211.80, 245.53/1728.66), keystrokes as printed; the
  intermediate points are typed as printed, so it runs without AP21.
- Unusual (script timing, not the program): with the runner's fixed key gap, a key pressed right
  after f TAN is lost while the HP-25 is still computing the tangent (first attempt failed: R5 held
  tan instead of ln tan, all 6 checks wrong). Adding `wait: 1` after f TAN and after f LN fixed it;
  no keys or values were changed.
