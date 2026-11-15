# HP-33E Statistics Applications: verification report

Book: HP-33E Statistics Applications 00033-90031 (February 1978), PDF `hp33e-stat-en.pdf`
(SHA-256 `2ff1407d…5ae2`); PDF page = book page + 2.
Listings: `pacs/programs-teenix/hp33e-statistics/NN <name>.txt` (read only, unchanged).
Every printed listing and example was read from the page images (110 dpi renders), not from the OCR.
Run with `build/native-small/np-program-loader-test build/all-calculators <dir>` on a temp copy of the
book folder (all 16 listings and 16 scripts). Every listing loaded and verified; every check passed, all on
the first run (final log below).

Key notes for all scripts:
- The 33E keymap has no PRGM/REG/FIX/SCI/ENG legends; the scripts key the shifted function on its key:
  f PRGM = `f CHS` (CLEAR PRGM), f REG = `f EEX` (CLEAR REG), f FIX n = `f SST n`. GSB nn is `GSB n n`.
- The calculator powers on in FIX 4, which is the format the book's displays use unless it sets another.
- Where the book prints `:` or `...` instead of the middle data entries, the script keys the remaining data
  from the book's table (no check, `wait: 3` before the next key); only displays the book prints are checked.
- `wait: 1` follows every check that is followed by more keys, so a key never lands on a running program.
- Printed listings that end with `GTO 00` (13 00) after the program's last step: our listings leave that
  step out (it is the cleared-memory filler that CLEAR PRGM restores), noted as "trailing GTO 00 only".
- Large numbers: the 33E display shows digit separators (`3,628,800.000`), as the book prints them, and the
  emulated display matches them as printed.

## 01 Covariance and Correlation Coefficient (Teenix: "Convariance")
- Pages: description and listing p4 (PDF 6); instructions and example p5 (PDF 7).
- Title: the program page says "Covariance and Correlation Coefficient"; the book's own contents page (PDF 5)
  misspells it "Corvariance"; Teenix's file name is "01 Convariance" (the listing's title line comes from the
  file name and is unchanged).
- Listing vs book: identical, steps 01-14. Book step 15 GTO 00 is not in our listing (trailing GTO 00 only).
- Example (7 data pairs, keystrokes transcribed; f PRGM f REG): counts 1.0000, 2.0000, 7.0000 (the book
  prints `:` for pairs 3-6, keyed from the data table); GSB 03 r = -0.9572; R/S s_xy = -354.1429; R/S
  s_xy' = -303.5510. PASS 6/6.

## 02 Moments and Skewness
- Pages: description p6 (PDF 8); listing p7 (PDF 9); instructions and data p8 (PDF 10); keystrokes p9 (PDF 11).
- Listing vs book: identical, steps 01-44. Book step 45 GTO 00 is not in our listing (trailing GTO 00 only).
- Example: 9 values from the table on p8 (the keystrokes print "..." after 4.2): 9.0000; GSB 05 mean 4.2111;
  R/S m2 1.3899; R/S m3 0.3864; R/S gamma1 0.2358. PASS 5/5. (The Solution lines round these to 4.21,
  1.39, 0.39, 0.24; the checks use the Keystrokes column, which prints all four decimals.)

## 03 Partial Correlation Coefficients
- Pages: description p9 (PDF 11); listing and instructions p10 (PDF 12); example p11 (PDF 13).
- Listing vs book: identical, steps 01-24 (24 GTO 01 ends the program; nothing printed after it).
- Example r12 = -.96, r13 = -.1, r23 = .12 (keystrokes transcribed): GSB 01 -0.9597; R/S 0.0547;
  R/S 0.0861. PASS 3/3.

## 04 Factorial
- Pages: listing p12 (PDF 14); instructions and examples p13 (PDF 15).
- Listing vs book: identical, steps 01-29 (29 divide ends; nothing printed after it).
- Examples: 5 GSB 01 = 120.0000; 10 GSB 01 = 3,628,800.000 (as printed, with separators). PASS 2/2.

## 05 Permutation
- Pages: description p13 (PDF 15); listing p14 (PDF 16); instructions and examples p15 (PDF 17).
- Listing vs book: identical, steps 01-44. Book step 45 GTO 00 is not in our listing (trailing GTO 00 only;
  the program falls through to it after step 44, and cleared memory holds the same GTO 00 there).
- Examples (f FIX 0 as the book keys it): 43 ENTER 3 GSB 01 = 74,046.; 73 ENTER 4 GSB 01 = 26,122,320.
  PASS 2/2.

## 06 Combination
- Pages: description p15-16 (PDF 17-18); listing p16 (PDF 18); instructions and examples p17 (PDF 19).
- Listing vs book: identical, steps 01-32. Book step 33 GTO 00 is not in our listing (trailing GTO 00 only).
- Examples (f FIX 0): 73 ENTER 4 GSB 01 = 1,088,430.; 43 ENTER 3 GSB 01 = 12,341. PASS 2/2.

## 07 Random Number Generator
- Pages: description p17 (PDF 19); listing, instructions and example p18 (PDF 20).
- Listing vs book: identical, steps 01-07. Book step 08 GTO 00 is not in our listing (trailing GTO 00 only).
- Example: f PRGM f FIX 2, seed .192743568 STO 0, then R/S: 0.07, 0.14, 0.34, 0.37 (the Keystrokes column,
  which ends "etc."), then three more R/S checked against the Solution line's continuation 0.17, 0.46, 0.82
  (instructions step 4: repeat step 3 as desired). PASS 7/7.

## 08 Normal Distribution
- Pages: description p19 (PDF 21); listing p20 (PDF 22); instructions and examples p21 (PDF 23).
- Listing vs book: identical, steps 01-39. Book step 40 GTO 00 is not in our listing (trailing GTO 00 only).
- Examples (constants r, b1-b5 stored as the keystrokes show): x = 1.18: f(x) 0.1989, Q(x) 0.1190;
  x = 2.28: 0.0297, 0.0113. PASS 4/4.

## 09 Inverse Normal Integral
- Pages: description p22 (PDF 24); listing p23 (PDF 25); instructions and examples p24 (PDF 26).
- Listing vs book: identical, steps 01-31. Book step 32 GTO 00 is not in our listing (trailing GTO 00 only).
- Examples (constants c0-c2, d1-d3 stored as the keystrokes show): Q = 0.12: 1.1751; Q = 0.05: 1.6452.
  PASS 2/2.

## 10 Exponential Curve Fit
- Pages: description p25 (PDF 27); listing and instructions p26 (PDF 28); example p27 (PDF 29).
- Listing vs book: identical, steps 01-13 (13 R/S ends; nothing printed after it).
- Example (keystrokes transcribed; f REG f PRGM): counts 1.0000-5.0000; GSB 05 a 3.4451; x<>y b -0.5820;
  R/S r^2 0.9803; 1.5 GSB 11 y-hat 1.4389. PASS 9/9.

## 11 Logarithmic Curve Fit
- Pages: description p28 (PDF 30); listing and instructions p29 (PDF 31); example p30 (PDF 32).
- Listing vs book: identical, steps 01-12 (12 R/S ends).
- Example: counts 1.0000-5.0000; GSB 05 a -47.0212; x<>y b 41.3945; R/S r^2 0.9798; 8 GSB 10 39.0562;
  14.5 GSB 10 63.6738. PASS 10/10.

## 12 Power Curve Fit
- Pages: description p30-31 (PDF 32-33); listing p31 (PDF 33); instructions and data p32 (PDF 34);
  keystrokes p32-33 (PDF 34-35).
- Listing vs book: identical, steps 01-15 (15 R/S ends).
- Example: 11 pairs from the table on p32 (the keystrokes print `:` for pairs 3-10): counts 1.0000, 2.0000,
  11.0000; GSB 06 a 0.0262; x<>y b 1.4556; R/S r^2 0.9355; 18 GSB 12 1.7609; 23 GSB 12 2.5159. PASS 8/8.

## 13 Chi-Square Evaluation
- Pages: description p34 (PDF 36); listing p35 (PDF 37); instructions and example p36 (PDF 38).
- Listing vs book: identical, steps 01-26 (26 GTO 04 ends).
- Example: f PRGM R/S 0.0000; 6 pairs from the table (the keystrokes print `:` for pairs 3-5): 1.0000,
  2.0000, 6.0000; RCL 1 chi^2 4.8444. PASS 5/5.

## 14 Paired t Statistic
- Pages: description p37 (PDF 39); listing and instructions p38 (PDF 40); example p39 (PDF 41).
- Listing vs book: identical, steps 01-18. Book step 19 GTO 00 is not in our listing (trailing GTO 00 only).
- Example: 5 pairs from the table (`:` for pairs 3-4): 1.0000, 2.0000, 5.0000; GSB 04 t -7.1554;
  GSB 13 df 4.0000. PASS 5/5.

## 15 t Statistic for Two Means
- Pages: description p39-40 (PDF 41-42); listing p41 (PDF 43); instructions and data p42 (PDF 44);
  keystrokes p43 (PDF 45).
- Listing vs book: identical, steps 01-48 (48 g RTN ends).
- Example (f REG; x-values and y-values from p42, entered with Sigma+; the keystrokes print "..."):
  8.0000; GSB 01 0.0000; 10.0000; 0 R/S t 1.7316; RCL 5 106.2500; RCL 3 92.5000. PASS 6/6.

## 16 One Sample Test Statistics for the Mean
- Pages: description p43 (PDF 45); listing and instructions p44 (PDF 46); example p45 (PDF 47).
- Listing vs book: identical, steps 01-18. Book step 19 GTO 00 is not in our listing (trailing GTO 00 only).
- Example (f REG; 16 values from the text, entered with Sigma+): 16.0000; 2 f PRGM R/S 0.0000;
  GSB 11 t -0.6919; 1 GSB 16 z -0.5650. PASS 4/4.

## Summary
16 programs: every printed listing identical to ours (9 printed listings end with a trailing GTO 00 that our listings
leave out); no misprints found. 16/16 programs have scripts; 80 checks, 80 pass.

## Final run log
    12 Power Curve Fit.txt Loaded and verified 15 steps (52 keys). (15 steps, 52 keys, 106064 cycles)
    PASS line 4: 10 ENTER 0.95 R/S => 1.0000 (shown 1.0000)
    PASS line 6: 12 ENTER 1.05 R/S => 2.0000 (shown 2.0000)
    PASS line 25: 35 ENTER 6.02 R/S => 11.0000 (shown 11.0000)
    PASS line 28: GSB 0 6 => 0.0262 (shown 0.0262)
    PASS line 30: x<>y => 1.4556 (shown 1.4556)
    PASS line 32: R/S => 0.9355 (shown 0.9355)
    PASS line 34: 18 GSB 1 2 => 1.7609 (shown 1.7609)
    PASS line 36: 23 GSB 1 2 => 2.5159 (shown 2.5159)
    01 Convariance.txt     Loaded and verified 14 steps (45 keys). (14 steps, 45 keys, 95690 cycles)
    PASS line 4: 26 ENTER 92 R/S => 1.0000 (shown 1.0000)
    PASS line 6: 30 ENTER 85 R/S => 2.0000 (shown 2.0000)
    PASS line 17: 74 ENTER 40 R/S => 7.0000 (shown 7.0000)
    PASS line 20: GSB 0 3 => -0.9572 (shown -0.9572)
    PASS line 22: R/S => -354.1429 (shown -354.1429)
    PASS line 24: R/S => -303.5510 (shown -303.5510)
    06 Combination.txt     Loaded and verified 32 steps (100 keys). (32 steps, 100 keys, 177200 cycles)
    PASS line 4: 73 ENTER 4 GSB 0 1 => 1,088,430. (shown 1,088,430.)
    PASS line 6: 43 ENTER 3 GSB 0 1 => 12,341. (shown 12,341.)
    05 Permutation.txt     Loaded and verified 44 steps (136 keys). (44 steps, 136 keys, 230552 cycles)
    PASS line 4: 43 ENTER 3 GSB 0 1 => 74,046. (shown 74,046.)
    PASS line 6: 73 ENTER 4 GSB 0 1 => 26,122,320. (shown 26,122,320.)
    03 Partial Correlation.txt Loaded and verified 24 steps (72 keys). (24 steps, 72 keys, 135704 cycles)
    PASS line 3: .96 CHS ENTER .1 CHS ENTER .12 GSB 0 1 => -0.9597 (shown -0.9597)
    PASS line 5: R/S => 0.0547 (shown 0.0547)
    PASS line 7: R/S => 0.0861 (shown 0.0861)
    09 Inv Normal Distribution.txt Loaded and verified 31 steps (85 keys). (31 steps, 85 keys, 154970 cycles)
    PASS line 9: 0.12 GSB 0 1 => 1.1751 (shown 1.1751)
    PASS line 11: 0.05 GSB 0 1 => 1.6452 (shown 1.6452)
    11 Logarithmic Curve Fit.txt Loaded and verified 12 steps (43 keys). (12 steps, 43 keys, 92726 cycles)
    PASS line 4: 3 ENTER 1.5 R/S => 1.0000 (shown 1.0000)
    PASS line 6: 4 ENTER 9.3 R/S => 2.0000 (shown 2.0000)
    PASS line 8: 6 ENTER 23.4 R/S => 3.0000 (shown 3.0000)
    PASS line 10: 10 ENTER 45.8 R/S => 4.0000 (shown 4.0000)
    PASS line 12: 12 ENTER 60.1 R/S => 5.0000 (shown 5.0000)
    PASS line 15: GSB 0 5 => -47.0212 (shown -47.0212)
    PASS line 17: x<>y => 41.3945 (shown 41.3945)
    PASS line 19: R/S => 0.9798 (shown 0.9798)
    PASS line 21: 8 GSB 1 0 => 39.0562 (shown 39.0562)
    PASS line 23: 14.5 GSB 1 0 => 63.6738 (shown 63.6738)
    13 Chi Square.txt      Loaded and verified 26 steps (83 keys). (26 steps, 83 keys, 152006 cycles)
    PASS line 3: f CHS R/S => 0.0000 (shown 0.0000)
    PASS line 5: 8 ENTER 9.6 R/S => 1.0000 (shown 1.0000)
    PASS line 7: 50 ENTER 46.75 R/S => 2.0000 (shown 2.0000)
    PASS line 16: 14 ENTER 9.15 R/S => 6.0000 (shown 6.0000)
    PASS line 18: RCL 1 => 4.8444 (shown 4.8444)
    14 Paired t Statistic.txt Loaded and verified 18 steps (59 keys). (18 steps, 59 keys, 116438 cycles)
    PASS line 4: 14 ENTER 17 R/S => 1.0000 (shown 1.0000)
    PASS line 6: 17.5 ENTER 20.7 R/S => 2.0000 (shown 2.0000)
    PASS line 13: 15.4 ENTER 17.2 R/S => 5.0000 (shown 5.0000)
    PASS line 16: GSB 0 4 => -7.1warning: interval_init() called more than once
    PASS line 18: GSB 1 3 => 4.0000 (shown 4.0000)
    10 Exponential Curve Fit.txt Loaded and verified 13 steps (46 keys). (13 steps, 46 keys, 97172 cycles)
    PASS line 4: .72 ENTER 2.16 R/S => 1.0000 (shown 1.0000)
    PASS line 6: 1.31 ENTER 1.61 R/S => 2.0000 (shown 2.0000)
    PASS line 8: 1.95 ENTER 1.16 R/S => 3.0000 (shown 3.0000)
    PASS line 10: 2.58 ENTER 0.85 R/S => 4.0000 (shown 4.0000)
    PASS line 12: 3.14 ENTER 0.5 R/S => 5.0000 (shown 5.0000)
    PASS line 15: GSB 0 5 => 3.4451 (shown 3.4451)
    PASS line 17: x<>y => -0.5820 (shown -0.5820)
    PASS line 19: R/S => 0.9803 (shown 0.9803)
    PASS line 21: 1.5 GSB 1 1 => 1.4389 (shown 1.4389)
    04 Factorial.txt       Loaded and verified 29 steps (91 keys). (29 steps, 91 keys, 163862 cycles)
    PASS line 3: 5 GSB 0 1 => 120.0000 (shown 120.0000)
    PASS line 5: 10 GSB 0 1 => 3,628,800.000 (shown 3,628,800.000)
    08 Normal Distribution.txt Loaded and verified 39 steps (103 keys). (39 steps, 103 keys, 181646 cycles)
    PASS line 9: 1.18 GSB 0 1 => 0.1989 (shown 0.1989)
    PASS line 11: R/S => 0.1190 (shown 0.1190)
    PASS line 13: 2.28 GSB 0 1 => 0.0297 (shown 0.0297)
    PASS line 15: R/S => 0.0113 (shown 0.0113)
    07 Random Number.txt   Loaded and verified 7 steps (30 keys). (7 steps, 30 keys, 73460 cycles)
    PASS line 6: R/S => 0.07 (shown 0.07)
    PASS line 8: R/S => 0.14 (shown 0.14)
    PASS line 10: R/S => 0.34 (shown 0.34)
    PASS line 12: R/S => 0.37 (shown 0.37)
    PASS line 14: R/S => 0.17 (shown 0.17)
    PASS line 16: R/S => 0.46 (shown 0.46)
    PASS line 18: R/S => 0.82 (shown 0.82)
    16 One Sample Test.txt Loaded and verified 18 steps (56 keys). (18 steps, 56 keys, 111992 cycles)
    PASS line 6: 2.68 Σ+ => 16.0000 (shown 16.0000)
    PASS line 8: 2 f CHS R/S => 0.0000 (shown 0.0000)
    PASS line 10: GSB 1 1 => -0.6919 (shown -0.6919)
    PASS line 12: 1 GSB 1 6 => -0.5650 (shown -0.5650)
    15 t Statistic Two Means.txt Loaded and verified 48 steps (141 keys). (48 steps, 141 keys, 237962 cycles)
    PASS line 6: 120 Σ+ => 8.0000 (shown 8.0000)
    PASS line 7: GSB 0 1 => 0.0000 (shown 0.0000)
    PASS line 11: 54 Σ+ => 10.0000 (shown 10.0000)
    PASS line 13: 0 R/S => 1.7316 (shown 1.7316)
    PASS line 15: RCL 5 => 106.2500 (shown 106.2500)
    PASS line 16: RCL 3 => 92.5000 (shown 92.5000)
    02 Moments and Skewness.txt Loaded and verified 44 steps (121 keys). (44 steps, 121 keys, 208322 cycles)
    PASS line 21: 4.9 R/S => 9.0000 (shown 9.0000)
    PASS line 24: GSB 0 5 => 4.2111 (shown 4.2111)
    PASS line 26: R/S => 1.3899 (shown 1.3899)
    PASS line 28: R/S => 0.3864 (shown 0.3864)
    PASS line 30: R/S => 0.2358 (shown 0.2358)
    (80 PASS, 0 FAIL; PASS: program loader)
