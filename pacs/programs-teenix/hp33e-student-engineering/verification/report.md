# HP-33E Student Engineering Applications: verification report

Book: HP-33E Student Engineering Applications 00033-90032 (April 1978), PDF `hp33e-studenteng-en.pdf`
(SHA-256 `d7493f44…35ca`); PDF page = book page + 2.
Listings: `pacs/programs-teenix/hp33e-student-engineering/NN <name>.txt` (read only, unchanged).
Every printed listing and example was read from the page images (110 dpi renders), not from the OCR.
Run with `build/native-small/np-program-loader-test build/all-calculators <dir>` on a temp copy of the
book folder (all 14 listings and 14 scripts). Every listing loaded and verified; every check passed (final
log below). Two first-run failures were in my expected-text spacing only (see 01 and 04).

Key notes for all scripts:
- The 33E keymap has no PRGM/REG/FIX/SCI/ENG legends; the scripts key the shifted function on its key:
  f PRGM = `f CHS`, f REG = `f EEX`, f FIX n = `f SST n`, f SCI n = `f GSB n`, f ENG n = `f GTO n`,
  f LN = `f 1`, f sqrt x = `f 0`. GSB nn is `GSB n n`.
- The calculator powers on in FIX 4 and DEG, which the book's examples assume unless they set another mode.
- **SCI/ENG displays.** The book prints an exponent one space after the mantissa (`125.8 03`). The display
  puts the exponent in its own field, so the trimmed display text has several spaces (`125.8    03`,
  `2.814   -06`, `5.2687   03`, `3.9141  -04`). Since 8c3ffcf8 `=>` counts runs of spaces as one, so the
  scripts now write the book's own spacing (`125.8 03`); the digits and exponents are exactly the printed
  ones. (The first-run failures below predate that change.)
- `wait: 1` follows every check that is followed by more keys; unchecked R/S or GSB steps that the next key
  could interrupt are followed by `wait: 1`-`3`.
- Printed listings that end with `GTO 00` (13 00) after the program's last step: our listings leave that
  step out (cleared-memory filler, restored by CLEAR PRGM), noted as "trailing GTO 00 only".
- Titles: Teenix's file names differ from the book in places ("10 Statis Equilibrium" = book "Static
  Equilibrium at a Point"; "13 Discounted Cash" = book "Discounted Cash Flow: Net Present Value, Internal
  Rate of Return"). The listings' title lines come from the file names and are unchanged.

## 01 Ohm's Law and Reactance Chart
- Pages: description p4 (PDF 6); listing p5 (PDF 7); instructions p6-7 (PDF 8-9); examples p7 (PDF 9).
- Listing vs book: identical, steps 01-35. Book step 36 GTO 00 is not in our listing (trailing GTO 00 only).
- Examples (f ENG 3; keystrokes transcribed): 1. f = 125.8 03; 2. C = 2.814 -06, X_L = 942.5 00;
  3. I = 276.0 -06, P = 95.22 -03. PASS 5/5.
- First run: 0/5, every value equal but written with one space before the exponent (shown `125.8    03`).
  Only the expected text's spacing changed (see SCI/ENG note above); no key or digit changed.

## 02 Resistors in Series or Parallel
- Pages: description and listing p8 (PDF 10); instructions and circuit p9 (PDF 11); keystrokes p10 (PDF 12).
- Listing vs book: identical, steps 01-23 (23 g RTN ends).
- Example (keystrokes transcribed; f REG f PRGM): Group 1 0.0000, 102.0000; Group 2 1.0000, 102.0000
  (R-down), 1,112.0000; Group 3 0.0000, 1,112.0000, 183.6637 (STO 2); Group 4 0.0000, 277.9130; total
  1.0000, 277.9130, 461.5767. PASS 13/13.

## 03 Exponential Growth or Decay
- Pages: description p10 (PDF 12); listing p11 (PDF 13); instructions and example 1 p12 (PDF 14);
  example 2 p13 (PDF 15).
- Listing vs book: identical, steps 01-44 (44 g RTN ends).
- Examples: 1. RC circuit, GSB 21 Xo = 168.7324; 2. cobalt 60, tau = 5.26/ln 2, GSB 01 Xt = 1.1549.
  PASS 2/2.

## 04 Black Body Thermal Radiation
- Pages: description p14-15 (PDF 16-17); listing and instructions p16-17 (PDF 18-19); example p18 (PDF 20).
- Listing vs book: identical, steps 01-37 (37 g RTN ends).
- Example (f SCI 4, SI constants as keyed): .55 GSB 05 T = 5.2687 03; GSB 09 E(lambda max) = 5.2229 03;
  .4 STO 6 GSB 09 = 3.9649 03; .7 STO 6 GSB 09 = 4.5934 03. PASS 4/4. The 4.3687 03 shown after each GSB 09
  is a PAUSE (the book marks it "Pause only" and "Ignore") and is not checked.
- Book note: beside the display 5.2687 03 the book's comment reads "(5.2698 x 10^3 K)". The display value is
  right (2.8978E3 / .55 = 5268.73); the comment's digits differ (a slip in the comment). The check uses the printed display.
- First run: 0/4, same spacing issue as 01 (I had written four spaces; the display has three). Only the
  expected text's spacing changed.

## 05 Ideal Gas Equation of State
- Pages: description p18-19 (PDF 20-21); listing p20 (PDF 22); instructions p21 (PDF 23); example p22 (PDF 24).
- Listing vs book: identical, steps 01-32 (32 g RTN ends).
- Example (f FIX 2 f PRGM; P = 0, V = 25000, n = .63, R = 83.14, T = 1200): 2.51 bar; 82.05 STO 4 GSB 16:
  2.48 atm. PASS 2/2.

## 06 Equations of Motion
- Pages: description p23 (PDF 25); listing p24 (PDF 26); instructions and example p25 (PDF 27).
- Listing vs book: identical, steps 01-44 (44 GTO 34 ends).
- Example (Vo = 15, a = 9.80665): 100 GSB 10 V = 46.7582; 100 GSB 32 t = 3.2384. PASS 2/2.

## 07 Natural Frequency of Oscillators
- Pages: description p26 (PDF 28); listing p27 (PDF 29); instructions p28 (PDF 30); examples p29 (PDF 31).
- Listing vs book: identical, steps 01-38. Book step 39 GTO 00 is not in our listing (trailing GTO 00 only).
- Examples: 1. f = 9.8892 Hz; 2. R/S then f SCI 4: k = 6.3165 08; 3. GSB 37: 9.7797 in.
  PASS 3/3.
- Example 3: the book prints 9.7797 (four decimals, no exponent) although example 2 left SCI 4 set, so on
  the calculator the display would read 9.7797 00. The script sets FIX 4 (`f SST 4`) before example 3 so the
  display shows the book's digits; the value is unchanged.

## 08 Kinetic Energy
- Pages: description p30 (PDF 32); listing p31 (PDF 33); instructions and example 1 p32 (PDF 34);
  example 2 p33 (PDF 35).
- Listing vs book: identical, steps 01-37 (37 GTO 13 ends).
- Examples: 1. GSB 04 (English); 775 ENTER 5.25 GSB 33 V = 97.4627; 775 ENTER GSB 19 then f SCI 4:
  3.9141-04 hp. 2. f FIX 4 GSB 01 (SI); 4.8 ENTER 3.5 R/S = 29.4000. PASS 3/3. (The initialisation displays
  64.3480 and 2.0000 appear only in the instructions table, not in the examples, and are not checked.)

## 09 RPM/Torque/Power
- Pages: description p33 (PDF 35); listing p34 (PDF 36); instructions and example 1 p35 (PDF 37);
  example 2 p36 (PDF 38).
- Listing vs book: identical, steps 01-41 (41 GTO 27 ends).
- Examples: 1. GSB 01 R/S; 11 ENTER 6500 GSB 28 = 8.8870 ft-lb; R/S = 12.0508 nt-m. 2. GSB 01; 20 ENTER .9
  divide 1600 GSB 35 = 3,723.3691 W; R/S = 4.9931 hp. PASS 4/4.

## 10 Static Equilibrium at a Point (Teenix: "Statis Equilibrium")
- Pages: description p37-38 (PDF 39-40); listing p39 (PDF 41); instructions p40 (PDF 42); example 1 p41
  (PDF 43); example 2 p42 (PDF 44).
- Listing vs book: identical, steps 01-48 (48 g RTN ends).
- Examples (DEG): 1. sin theta1 -0.7526, sin theta2 0.0000, R1 -664.3841, R2 437.5000; 2. 0.5000, 0.8192,
  R1 90.9770, R2 50.1910. PASS 8/8.

## 11 Vector Cross Product
- Pages: description and listing p43 (PDF 45); instructions and example p44 (PDF 46).
- Listing vs book: identical, steps 01-23. Book step 24 GTO 00 is not in our listing (trailing GTO 00 only).
- Example A = (2, 5, 2), B = (3, 3, -4): -26.0000, 14.0000, -9.0000. PASS 3/3.

## 12 Angle Between, Norm and Dot Product of Vectors
- Pages: description p44-45 (PDF 46-47); listing p45 (PDF 47); instructions and example p46 (PDF 48).
- Listing vs book: identical, steps 01-19. Book step 20 GTO 00 is not in our listing (trailing GTO 00 only).
- Example a = (2, 5, 2), b = (3, 3, -4), DEG: |a| 5.7446, |b| 5.8310, a.b 13.0000, theta 67.1635. PASS 4/4.

## 13 Discounted Cash Flow: Net Present Value, Internal Rate of Return (Teenix: "Discounted Cash")
- Pages: description p47 (PDF 49); listing p48 (PDF 50); instructions and cash-flow table p49 (PDF 51);
  keystrokes p50 (PDF 52).
- Listing vs book: identical, steps 01-23 (23 GTO 09 ends).
- Example (f FIX 2; V0 = -150,000, i = 0.1, f PRGM): NPV after years 1-5: -122,727.27, -100,991.74,
  -63,426.00, -25,450.45, 2,615.20. PASS 5/5. The period number k shows only during a PAUSE and is not
  checked.

## 14 Compound Amount
- Pages: description p50-51 (PDF 52-53); listing p52 (PDF 54); instructions p53 (PDF 55); examples p54
  (PDF 56).
- Listing vs book: identical, steps 01-47 (47 g RTN ends).
- Examples: 1. n = 20, PV = -1000, FV = 1500: GSB 10 i = 0.0205; 4 x = 0.0819. 2. f FIX 2; n = 20,
  i = .0575/4, FV = 3000: GSB 20 PV = -2,255.02. PASS 3/3.

## Summary
14 programs: every printed listing identical to ours (4 printed listings end with a trailing GTO 00 that our
listings leave out); no misprints in the listings. Book-text notes: 04's comment "5.2698 x 10^3 K" beside the
correct display 5.2687 03; 07 example 3 prints a FIX 4 result while SCI 4 is still set from example 2 (the
script sets FIX 4). 14/14 programs have scripts; 61 checks, 61 pass.

## Final run log
    04 Black Body.txt      Loaded and verified 37 steps (109 keys). (37 steps, 109 keys, 190538 cycles)
    PASS line 10: .55 GSB 0 5 => 5.2687   03 (shown 5.2687   03)
    PASS line 12: GSB 0 9 => 5.2229   03 (shown 5.2229   03)
    PASS line 15: .4 STO 6 GSB 0 9 => 3.9649   03 (shown 3.9649   03)
    PASS line 17: .7 STO 6 GSB 0 9 => 4.5934   03 (shown 4.5934   03)
    12 Angle Between.txt   Loaded and verified 19 steps (64 keys). (19 steps, 64 keys, 123848 cycles)
    PASS line 11: RCL 0 f 0 => 5.7446 (shown 5.7446)
    PASS line 12: RCL 1 f 0 => 5.8310 (shown 5.8310)
    PASS line 13: RCL 2 => 13.0000 (shown 13.0000)
    PASS line 14: GSB 1 3 => 67.1635 (shown 67.1635)
    08 Kinetic Energy.txt  Loaded and verified 37 steps (103 keys). (37 steps, 103 keys, 181646 cycles)
    PASS line 6: 775 ENTER 5.25 GSB 3 3 => 97.4627 (shown 97.4627)
    PASS line 10: f GSB 4 => 3.9141  -04 (shown 3.9141  -04)
    PASS line 15: 4.8 ENTER 3.5 R/S => 29.4000 (shown 29.4000)
    09 RPM Torque Power.txt Loaded and verified 41 steps (110 keys). (41 steps, 110 keys, 192020 cycles)
    PASS line 8: 11 ENTER 6500 GSB 2 8 => 8.8870 (shown 8.8870)
    PASS line 10: R/S => 12.0508 (shown 12.0508)
    PASS line 15: 20 ENTER .9 ÷ 1600 GSB 3 5 => 3,723.3691 (shown 3,723.3691)
    PASS line 17: R/S => 4.9931 (shown 4.9931)
    13 Discounted Cash.txt Loaded and verified 23 steps (71 keys). (23 steps, 71 keys, 134222 cycles)
    PASS line 7: 3 EEX 4 R/S => -122,727.27 (shown -122,727.27)
    PASS line 9: 26300 R/S => -100,991.74 (shown -100,991.74)
    PASS line 11: 5 EEX 4 R/S => -63,426.00 (shown -63,426.00)
    PASS line 13: 55600 R/S => -25,450.45 (shown -25,450.45)
    PASS line 15: 45200 R/S => 2,615.20 (shown 2,615.20)
    10 Statis Equilibrium.txt Loaded and verified 48 steps (136 keys). (48 steps, 136 keys, 230552 cycles)
    PASS line 4: 8 CHS ENTER 7 CHS GSB 0 1 => -0.7526 (shown -0.7526)
    PASS line 6: 0 ENTER 10 CHS GSB 0 9 => 0.0000 (shown 0.0000)
    PASS line 8: 90 CHS ENTER 500 GSB 1 7 => -664.3841 (shown -664.3841)
    PASS line 10: R/S => 437.5000 (shown 437.5000)
    PASS line 13: 30 GSB 0 3 => 0.5000 (shown 0.5000)
    PASS line 15: 125 GSB 1 1 => 0.8192 (shown 0.8192)
    PASS line 17: 240 ENTER 100 GSB 1 7 => 90.9770 (shown 90.9770)
    PASS line 19: R/S => 50.1910 (shown 50.1910)
    02 Resistors.txt       Loaded and verified 23 steps (78 keys). (23 steps, 78 keys, 144596 cycles)
    PASS line 5: R/S => 0.0000 (shown 0.0000)
    PASS line 11: GSB 1 2 => 102.0000 (shown 102.0000)
    PASS line 14: GSB 0 3 => 1.0000 (shown 1.0000)
    PASS line 16: R↓ => 102.0000 (shown 102.0000)
    PASS line 23: GSB 1 2 => 1,112.0000 (shown 1,112.0000)
    PASS line 26: R/S => 0.0000 (shown 0.0000)
    PASS line 28: R↓ => 1,112.0000 (shown 1,112.0000)
    PASS line 33: GSB 1 2 => 183.6637 (shown 183.6637)
    PASS line 37: R/S => 0.0000 (shown 0.0000)
    PASS line 43: GSB 1 2 => 277.9130 (shown 277.9130)
    PASS line 46: GSB 0 3 => 1.0000 (shown 1.0000)
    PASS line 48: R↓ => 277.9130 (shown 277.9130)
    PASS line 53: GSB 1 2 => 461.5767 (shown 461.5767)
    03 Exponential.txt     Loaded and verified 44 steps (131 keys). (44 steps, 131 keys, 223142 cycles)
    PASS line 6: GSB 2 1 => 168.7324 (shown 168.7324)
    PASS line 11: GSB 0 1 => 1.1549 (shown 1.1549)
    PASS line 7: R/S => 9.8892 (shown 9.8892)
    PASS line 13: f GSB 4 => 6.3165   08 (shown 6.3165   08)
    PASS line 20: GSB 3 7 => 9.7797 (shown 9.7797)
    14 Compound Amount.txt Loaded and verified 47 steps (145 keys). (47 steps, 145 keys, 243890 cycles)
    PASS line 6: 1500 STO 5 GSB 1 0 => 0.0205 (shown 0.0205)
    PASS line 8: 4 × => 0.0819 (shown 0.0819)
    PASS line 13: 3000 STO 5 GSB 2 0 => -2,255.02 (shown -2,255.02)
    06 Equations of Motion.txt Loaded and verified 44 steps (125 keys). (44 steps, 125 keys, 214250 cycles)
    PASS line 6: 100 GSB 1 0 => 46.7582 (shown 46.7582)
    PASS line 8: 100 GSB 3 2 => 3.2384 (shown 3.2384)
    11 Vector Cross Product.txt Loaded and verified 23 steps (69 keys). (23 steps, 69 keys, 131258 cycles)
    PASS line 6: GSB 0 1 => -26.0000 (shown -26.0000)
    PASS line 8: R/S => 14.0000 (shown 14.0000)
    PASS line 10: R/S => -9.0000 (shown -9.0000)
    01 Ohms Law.txt        Loaded and verified 35 steps (112 keys). (35 steps, 112 keys, 194984 cycles)
    PASS line 6: 160 EEX CHS 6 ENTER .01 EEX CHS 6 GSB 0 1 => 125.8    03 (shown 125.8    03)
    PASS line 9: 60 ENTER 2.5 GSB 0 5 => 2.814   -06 (shown 2.814   -06)
    PASS line 11: 60 ENTER 2.5 GSB 1 4 => 942.5    00 (shown 942.5    00)
    PASS line 14: 345 ENTER 1.25 EEX 6 GSB 2 4 => 276.0   -06 (shown 276.0   -06)
    PASS line 16: 345 ENTER 1.25 EEX 6 GSB 2 7 => 95.22   -03 (shown 95.22   -03)
    05 Ideal Gas.txt       Loaded and verified 32 steps (101 keys). (32 steps, 101 keys, 178682 cycles)
    PASS line 7: .63 ENTER 83.14 ENTER 1200 R/S => 2.51 (shown 2.51)
    PASS line 10: 82.05 STO 4 GSB 1 6 => 2.48 (shown 2.48)
    (61 PASS, 0 FAIL; PASS: program loader)
