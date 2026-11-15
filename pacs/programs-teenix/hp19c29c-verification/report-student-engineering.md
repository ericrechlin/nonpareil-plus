# HP-19C/HP-29C Solutions: Student Engineering (00029-90014): verification report

Book: /tmp/np-teenix-15b/manuals/hp19c29c-sol-student.pdf (48 PDF pages; book page N = PDF page N+4).
Listings: pacs/programs-teenix/hp19c29c-student-engineering/29c/ (12 files).
Scripts: /tmp/np-teenix-15b/scripts/29c/student-engineering/*.script (same base names as the listings).

## How the comparison was done
Every program listing in this book is an HP-19C printer tape (PRINT PRGM). It shows mnemonics only, with no key codes;
the examples are 19C tapes too. So each step of our listing was decoded to a mnemonic using the HP-29C key legends
(the nonpareil 29c key and overlay images: f = 14, g = 15; row keys 11 SST, 12 GSB, 13 GTO, 21 x<>y, 22 R-down/i,
23 STO, 24 RCL, 25 S+, 31 ENTER, 32 CHS, 33 EEX (f: CLEAR REG), 34 CLx, 41 -, 51 +, 61 x, 71 /, 73 . (f LASTx, g pi), 74 R/S (g 1/x), and so on).
Each decoded step was then checked against the printed tape on the page image. Pages were zoomed (200-500 dpi) wherever a digit was faint.
The book's final R/S step is cleared memory (code 74) and is not in our listings, as expected.

Every page with examples and every listing page is printed HP-19C output. Printing was not checked.

Runner: np-program-loader-test, run on a fresh temp dir holding only the listing and its script. The only FAIL from any run is the
generic "only 1 handbook programs found".

General observations (they affect how the scripts are written, not the listings):
- In this runner the calculator starts in FIX 2, not FIX 4 (a bare `CLx => 0.0000` showed `0.00`). Every script therefore sets
  its display format explicitly. The book prints FIX 2 results but almost never gives format keys, so where noted "FIX 2 set by us"
  the script keys `f #11 2` only to show the printed digit count. Programs 1 and 3 use the book's own ENG 4, and program 2 its own FIX 2.
- Exponent displays are written as the emulator shows them, e.g. printed `125.82+03` = display `125.82    03`, printed `3.91-04` = `3.91     -04`.
- Unchecked GSB / R/S lines are followed by `wait: 5`. With `wait: 1`, program 11's GSB 4, which uses slow polar/rectangular
  conversions, was still running when the next keys arrived, and the result was wrong (148.00 / 228.00 instead of -106.00 / 220.00).
  With longer waits it gives the book's values.
- In program 4, a key sent right after `f LN` on the same `keys:` line was lost (`5.26 ENTER 2 f 7 /` left 0.69 in X). The script
  splits the line after LN.

## 01 Resistive Reactive. Book pp. 1-4 (PDF 5-8)
- Listing (p. 4, PDF 8): 49 printed steps; steps 01-48 identical to ours; step 49 R/S is cleared memory.
- Examples (p. 2, PDF 6), ENG 4 as printed: fr = 125.82+03; C = 2.8145-06; XL = 942.48+00; P = 95.220-03; I = 276.00-06;
  R3 = 80.000+00; with 50 ohm 30.769+00; required element 133.33+00. **PASS 8/8**.
- Note: the tape prints keyed-in numbers as "60.0000" even though results are in ENG. This is how the 19C prints entries, and it does not matter here.

## 02 Impedance Ladder Network. Book pp. 5-7 (PDF 9-11)
- Listing (p. 7, PDF 11): 71 steps; 01-70 identical (06 CLRG = 14 33; 25 X=0?, 49/59 X!=0?; 11/70 ->P, 16 ->R); 71 R/S cleared.
- Example (p. 5, PDF 9), the book's FIX 2: 4 MHz; 50 ohm || -> |Z| 50.00, angle 0.00; 2400 pF || -> 15.74, -71.66; series 2.56 uH -> 49.65, 84.28;
  796 pF || -> 497.69, 0.98. **PASS 8/8**. (The value of w after GSB 1 is not printed, so it is not checked.)

## 03 Standard Resistance. Book pp. 8-10 (PDF 12-14)
- Listing (p. 10, PDF 14): 86 steps; 01-85 identical (20 ST-4 = 23 41 04; 27/60/65 X>Y?, 45 X<=Y?, 74 X!=Y?); 86 R/S cleared.
- Examples (p. 8, PDF 12), ENG 4 as printed: 5%: 430.00+00, 110.00+03, 3.6000+06; 10%: 470.00+00, 120.00+03, 3.3000+06;
  20%: 470.00+00, 100.00+03, 3.3000+06. **PASS 9/9**. (At low zoom the faint 10% value looks like 3.7000+06. At 400 dpi it is clearly 3.3000+06.)

## 04 Exponential Growth Decay. Book pp. 11-13 (PDF 15-17)
- Listing (p. 13, PDF 17): 50 steps; 01-49 identical; 50 R/S cleared.
- Examples (p. 11, PDF 15), FIX 2 set by us: ex. 1 initial voltage 168.73; ex. 2 cobalt-60 activity 1.15. **PASS 2/2**.
  (The key after LN was split onto its own line; see above.)

## 05 Equations of Motion. Book pp. 14-16 (PDF 18-20)
- Listing (p. 16, PDF 20): 91 steps; 01-90 identical (81 RCL i = 24 22); 91 R/S cleared.
- Examples (pp. 14-15, PDF 18-19), FIX 2 set by us: a = 7.33, x(5 s) = 348.33, x(5)-x(4) = 84.33; runway 1120.37, time 12.22. **PASS 5/5**.

## 06 Kinetic Energy. Book pp. 17-19 (PDF 21-23)
- Listing (p. 19, PDF 23): 52 steps; 01-51 identical; 52 R/S cleared.
- Examples (p. 17, PDF 21), FIX 2 set by us (the user instructions show 2.00 / 64.35): GSB 2 64.35, W 5.25, v 97.46, K.E. 775.00,
  hp 3.91-04; GSB 1 2.00, K.E. 29.40. **PASS 7/7**.

## 07 RPM Torque Power. Book pp. 20-22 (PDF 24-26)
- Listing (p. 22, PDF 26): 72 steps; 01-71 identical (36 STO i = 23 22, 38 DSZ, 41 X=0?, 42 GTO i = 13 22, 43 ISZ); 72 R/S cleared.
- Examples (p. 20, PDF 24) plus the GSB 3/4 outputs in the user instructions (p. 21, PDF 25), FIX 2 set by us: GSB 4 5251.41; torque 8.89 ft-lb,
  12.05 nt-m; GSB 3 1.36; power 3723.37 W, 4.99 hp. **PASS 6/6**.

## 08 Blackbody Thermal Radiation. Book pp. 23-27 (PDF 27-31)
- Listing (p. 27, PDF 31): 95 steps; 01-94 identical (12 ST-8, 44 ST+9, 50 X<=Y?, 89 ST.0 = 23 .0, 93 RC.0 = 24 .0); 95 R/S cleared.
- Examples (pp. 24-25, PDF 28-29), FIX 2 set by us: ex. 1 4.97, then 2.64 %; ex. 2 0.55, T = 9483.64, 4670556.56, 13857578.83,
  33.70 %, 1168606.94, 8.43 %. **PASS 9/9**. Faint tape digits were cross-checked with an independent series computation, which agrees
  to the printed precision.
- Unusual: in ex. 2, GSB 4 (two numerical series) runs longer than the runner's 30 s check window (the book warns "a minute or more").
  The script sends GSB 4 unchecked, waits 60 s, then checks the display with an empty `keys:` line.

## 09 Conservation of Energy. Book pp. 28-31 (PDF 32-35)
- Listing (p. 31, PDF 35): 47 steps; 01-46 identical (08 ABS, 23 ST+8); 47 R/S cleared.
- Examples (p. 29, PDF 33), FIX 2 set by us: ex. 1 GSB 1 0.00, 43.33, 42.66, 80.21, 0.14, 1424.29; ex. 2 GSB 1 0.00, -52710.82;
  ex. 3 245.17, 208.39, 4167826.25. **PASS 11/11**. (The two 0.00 values after GSB 1 come from the user instructions, p. 30.)
- Note: the user-instructions output column (p. 30, PDF 34) shows "1.00" after `4632.48 STO 7`. STO does not change the display, so this
  looks like a misprint in the output column. It was not checked.

## 10 MOHR Circle. Book pp. 32-35 (PDF 36-39)
- Listing (p. 35, PDF 39): 38 steps; 01-37 identical (09 ST+1, 12 ST/1, 15 ->P, 33 TAN^-1 = 15 54); 38 R/S cleared.
- Example (p. 33, PDF 37), FIX 2 set by us, DEG: s1 25524.17, s2 -5524.17, theta 7.47, theta_s -37.53, s_smax 15524.17. **PASS 5/5**.

## 11 Polynomial Evaluation. Book pp. 36-38 (PDF 40-42)
- Listing (p. 38, PDF 42; that page has no "Program Listings" heading): 60 steps; 01-59 identical (02 ISZ, 03 STO i, 10/14 RCL i,
  12/17 DSZ); 60 R/S cleared.
- Examples (p. 36, PDF 40), FIX 2 set by us, CLEAR REG keyed as `f EEX` (the book's "f REG"): ex. 1 f(2.5) 267.72, f(-5) -29.00;
  ex. 2 GSB 3 0.00 (from the user instructions, p. 37), Re -106.00, Im 220.00. **PASS 5/5** (with `wait: 5` after each unchecked GSB 4; see above).

## 12 Sin Cos Exp Integrals. Book pp. 39-41 (PDF 43-45)
- Listing (p. 41, PDF 45; faint print, read at 220-500 dpi): 67 steps; 01-66 identical (26/65 X!=Y?, 39/50 RC.0 = 24 .0); 67 R/S cleared.
  Step 22 looks like "STO7" at low zoom. At 500 dpi it is the same "3" glyph as RCL3 at step 20, so it is STO3, which matches ours (23 03).
- Examples (p. 40, PDF 44), FIX 2 set by us: Si(.69) 0.67, Si(.98) 0.93, Ci(1.38) 0.46, Ci(5) -0.19, Ei(1.59) 3.57, Ei(.61) 0.80.
  **PASS 6/6**.

## Summary
All 12 listings match the book's printed tapes step for step. The only extra step in the book is a trailing R/S that is cleared memory.
No book misprints were found in the listings, which have no key codes to contradict. All 81 published example checks pass.
