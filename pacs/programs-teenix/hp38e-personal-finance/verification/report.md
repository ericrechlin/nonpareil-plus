# HP-38E Personal Finance Applications: verification report

> Since this report: the emulated-38E faults described here (i with a payment, g ŷ,r, the key after IRR, RCL after √x in a running program) were the emulation of the 38E's ROM bank select, fixed in the emulator (doc/native/upstream-notes/spice-38e-bank-select.md). Every check that was commented out as "# FAILS" for them was restored and passes; none is disabled.

> Since this report: the 05 Bond Purchased example runs on `05 Bond Purchased-book.txt` (step 39 RCL 0, as HP prints it), where -0.26 and -97.51 pass (89 checks in the book); the Teenix-faithful listing has no script and says not to load it.

Book: HP-38E/38C Personal Finance Applications, 00038-90052 Rev. B (printed 1/82), PDF `hp38e38c-finance-en.pdf` (SHA-256 `5991d811d6bd34cd…`); PDF page = book page + 2.
Listings: `pacs/programs-teenix/hp38e-personal-finance/*.txt` (read only, unchanged).
Run with `build/native-small/np-program-loader-test build/all-calculators <tmp copy of the folder>`. Every listing loads and verifies; every active check passes (final log below). Two programs have checks left commented out as `# FAILS:` (04, 05; see below).

Key notes for all scripts:
- The book's printed listings were read from the page images (110 dpi; 250 dpi where a code needed a closer look) and compared step by step, keycodes against keycodes.
- 38E key spellings: f CLEAR ALL = `f CLx`, f CLEAR FIN = `f CHS`, GTO nn = `g 7 nn`, g LN = `g %`, g 12÷ = `g i`, g 12× = `g n`. (The script keymap names keys by their primary legend.)
- The BEGIN/END switch is also the Date Format switch (D.MY/BEGIN, M.DY/END): `switch: 1 0` = BEGIN (D.MY), `switch: 1 1` = END (M.DY), the power-on position. Position 0 = BEGIN was confirmed on the 01 example: in END the first result is 268,759.27 instead of the printed 290,730.34. Each script sets the position the book's example shows.
- The 38E display uses digit separators (290,730.34); the checks use the display as the book prints it.
- `wait: 1` follows every check that is followed by more keys, so a key never lands on a still-running program.
- Values shown only during PAUSE are not checked.
- Teenix's set has no 07: the book's seventh chapter (Real Estate Equity Investment Analysis, book pages 25-29) and the True APR and Rent Versus Buy chapters (pages 33-38) are keystroke procedures with no program; only the Homeowner's chapter (08) of the later chapters has one. Nothing is missing.

## 01 Tax Free Retirement (Tax Free Individual Retirement (IRA) or Keogh Plan)
- Pages: description p4 (PDF 6); listing and instructions 1-4 p5 (PDF 7); instructions and example p6 (PDF 8); keystrokes p7 (PDF 9).
- Listing vs book: identical, steps 01-37 (37 g GTO 17 ends the program; nothing printed after it).
- Example: 35 years, 8.175%, 40% tax, $1500 a year; BEGIN. The book's keystrokes, with the entry displays checked (0.00, 40.00, 35.00, 8.18, -1,500.00), then 290,730.34, -52,500.00, 238,230.34, 232,584.27, 21,784.53, 83,616.05, 7,831.73. PASS 12/12.

## 02 Stock Portfolio (Stock Portfolio Evaluation and Analysis)
- Pages: description and listing 01-15 p8 (PDF 10); listing 16-62 p9 (PDF 11); instructions and example p10 (PDF 12); keystrokes continued p11 (PDF 13).
- Listing vs book: identical, steps 01-61. Book step 62 = 25 7 00 g GTO 00 is not in our listing (trailing filler only).
- Example: the four stocks of the table on page 10 (prices keyed as the book's XX.ND form, e.g. 25.58 for 25 5/8), then g GTO 48. Every display the book prints is checked: entry echoes, the 1.00 shown after each purchase price, the % changes 6.34, 10.74, 6.95, -1.34, then 45,731.25, 46,418.75, 1.50, 2,567.50, 5.53, 0.77. PASS 27/27.

## 03 US Treasury (U.S. Treasury Bill Valuation)
- Pages: description and listing p12 (PDF 14); instructions and example p13 (PDF 15).
- Listing vs book: identical, steps 01-18. Book step 19 = 25 7 00 g GTO 00 is not in our listing (trailing filler only).
- Example: three bills, switch at M.DY (shown in the book's figure). 99.00, 98.45, 98,453.13; 126.00, 98.12, 49,059.38; 36.00, 99.50 (ask only, ENTER R/S), 69,650.00. PASS 9/9.

## 04 True Annual Growth (True Annual Growth Rate of an Investment Portfolio)
- Pages: description p14 (PDF 16); listing 01-57 p15 (PDF 17); listing 58-71, registers and instructions p16 (PDF 18); example p17 (PDF 19); example continued p18 (PDF 20).
- Listing vs book: identical, steps 01-71 (nothing printed after step 71).
- Example: final value $9,050 on 7/01/1977, seven transactions (page 17), M.DY. The book's keystrokes; checks on every printed display: 0.00, 7.01, 9,050.00, 0.10, 2.00, then each transaction's amount and its stored value (4,150.00 / 4,150.06 ... 1,000.00 / 1,000.01). PASS 19/19.
- **FAILS (5 checks commented out):** g GTO 18 R/S should stop on 5.90 (effective continuous rate), then RCL i 0.06, 1 + 1.06, g LN 0.06, 100 × 5.73. On the 38e model the run stops with "Error 6". The differences between approximations (-.04 ... -0.00000001) show only during PSE and are not checked.
  - The same listing and script with `model: 38c` (scratch copy) stop on 5.90 and give 0.06, 1.06, 0.06, 5.73: all printed values. The search needs between 90 and 120 emulated seconds on the 38C (wait 60 s plus the 30 s check window: no result; wait 90 s: result), so the script waits 300 s before the commented check.
  - Diagnosis: on the emulated 38E, after a running program executes f √x (24 21; steps 33 and 63 here), RCL and LAST X return wrong values (0.00, or 0.001, instead of the register's contents). Minimal case, keyed as a 5-step program: 4, f √x, 5, RCL i, R/S with i = 0.1 shows 0.00 on the 38e and 0.10 on the 38c. The same keys from the keyboard (not in a program) work on the 38e. In this program, the solver loop RCLs i and PV after step 33, and the run ends in Error 6. This is not one of the three known emulated-38E faults (Error 3 solving i with PMT; g ŷ,r giving 0.00; the first key after IRR being lost). A single-step (g SST) trace in RUN mode was unreliable on the 38e (it showed odd intermediate values even where R/S gives the right answer), so it was not used as evidence.

## 05 Bond Purchased (Bond Purchased Between Coupons)
- Pages: description and listing 01-23 p19 (PDF 21); listing 24-54, registers and instructions 1-6 p20 (PDF 22); instructions 7-10 and example p21 (PDF 23).
- Listing vs book: **one difference. Step 39: book 22 0 (RCL 0), ours 0 (the digit 0).** Read at 250 dpi: the key column says RCL 0 and the code column 22 0. All other steps are identical (01-53). Book step 54 = 25 7 00 g GTO 00 is not in our listing (trailing filler only).
  - The book's code is right, not a misprint: steps 38-40 are RCL 6 (last coupon date), RCL 0 (settlement date, stored in R0 per the register table), f ΔDAYS (days from the last coupon to settlement). With the digit 0, ΔDAYS gets the date 0.
- Example: settlement 1/03/1977, next coupon 6/14/1977, 28 coupons, 4.75% coupon, 5% yield; END. Entry checks 1.03, 6.14, 28.00, 2.38, 2.50, 100.00 PASS 6/6.
- **FAILS (2 checks commented out):** R/S should give -0.26 (accrued interest) and R/S -97.51 (price). With our listing the first R/S stops with "Error 8" (calendar), because of step 39. A scratch copy of the listing with step 39 = 22 0 (the book's code) gives -0.26 and -97.51 with the same keys. The listing is not changed (it is generated from Teenix's dump).

## 06 True Cost Insurance (The True Cost of an Insurance Policy)
- Pages: description p22 (PDF 24); listing and registers p23 (PDF 25; the page's running head misprints the chapter title as "Bond Purchased Between Coupons"); instructions and example p24 (PDF 26).
- Listing vs book: identical, steps 01-34. Book step 35 = 25 7 00 g GTO 00 is not in our listing (trailing filler only).
- Example: $50,000 policy, premium $1,010, dividend $165, cash value $3,302 to $4,104, 6%, $3.00 per $1,000. Checks 0.00, 1,010.00, 3,302.00, 165.00, 50,000.00, then 6.57 (YPT) and 2.20 (%). PASS 7/7. The display after 4104 STO 3 is printed "4.104.00" (a period in place of the comma), so it is not checked; the book's value is not changed.

## 08 Homeowners Monthy (Homeowner's Monthly Payment Estimator)
- Pages: description and keystroke procedure p30 (PDF 32); keystrokes continued and listing p31 (PDF 33); instructions 9 and program example p32 (PDF 34).
- Listing vs book: identical, steps 01-20 (nothing printed after step 20).
- Example (the program's, page 32): $39,000 house, 9 3/4% for 35 years, 10% down, $25 per thousand tax; END. 0.81, 420.00, 39,000.00, 10.00, -376.30; at 10 1/2%: -396.50; 20% down: -361.47. PASS 7/7. The keystroke-only procedure on pages 30-31 (same answer, -376.30) does not use the program and is not transcribed.

## Final run log
    06 True Cost Insurance.txt Loaded and verified 34 steps (137 keys). (34 steps, 137 keys, 166534 cycles)
    PASS line 4: f CLx => 0.00 (shown 0.00)
    PASS line 5: 1010 STO 1 => 1,010.00 (shown 1,010.00)
    PASS line 6: 3302 STO 2 => 3,302.00 (shown 3,302.00)
    PASS line 9: 165 STO 4 => 165.00 (shown 165.00)
    PASS line 10: 50000 STO 5 => 50,000.00 (shown 50,000.00)
    PASS line 12: 6 R/S => 6.57 (shown 6.57)
    PASS line 14: 3 R/S => 2.20 (shown 2.20)
    01 Tax Free Retirement.txt Loaded and verified 37 steps (145 keys). (37 steps, 145 keys, 175990 cycles)
    PASS line 5: f CLx => 0.00 (shown 0.00)
    PASS line 6: 40 STO 3 => 40.00 (shown 40.00)
    PASS line 7: 35 n => 35.00 (shown 35.00)
    PASS line 8: 8.175 i => 8.18 (shown 8.18)
    PASS line 9: 1500 CHS PMT => -1,500.00 (shown -1,500.00)
    PASS line 11: FV => 290,730.34 (shown 290,730.34)
    PASS line 14: R/S => -52,500.00 (shown -52,500.00)
    PASS line 17: R/S => 238,230.34 (shown 238,230.34)
    PASS line 20: R/S => 232,584.27 (shown 232,584.27)
    PASS line 23: R/S => 21,784.53 (shown 21,784.53)
    PASS line 26: R/S => 83,616.05 (shown 83,616.05)
    PASS line 29: R/S => 7,831.73 (shown 7,831.73)
    05 Bond Purchased.txt  Loaded and verified 53 steps (207 keys). (53 steps, 207 keys, 249274 cycles)
    PASS line 5: 1.031977 STO 0 => 1.03 (shown 1.03)
    PASS line 6: 6.141977 STO 1 => 6.14 (shown 6.14)
    PASS line 7: 28 STO 2 => 28.00 (shown 28.00)
    PASS line 8: 4.75 ENTER 2 ÷ STO 3 => 2.38 (shown 2.38)
    PASS line 9: 5 ENTER 2 ÷ STO 4 => 2.50 (shown 2.50)
    PASS line 10: 100 STO 5 => 100.00 (shown 100.00)
    03 US Treasury.txt     Loaded and verified 18 steps (79 keys). (18 steps, 79 keys, 97978 cycles)
    PASS line 6: 2.051979 ENTER 5.151979 R/S => 99.00 (shown 99.00)
    PASS line 8: 5.75 ENTER 5.5 R/S => 98.45 (shown 98.45)
    PASS line 10: 100000 R/S => 98,453.13 (shown 98,453.13)
    PASS line 13: 11.151979 ENTER 3.201980 R/S => 126.00 (shown 126.00)
    PASS line 15: 5.5 ENTER 5.25 R/S => 98.12 (shown 98.12)
    PASS line 17: 50000 R/S => 49,059.38 (shown 49,059.38)
    PASS line 20: 12.101979 ENTER 1.151980 R/S => 36.00 (shown 36.00)
    PASS line 22: 5 ENTER R/S => 99.50 (shown 99.50)
    PASS line 24: 70000 R/S => 69,650.00 (shown 69,650.00)
    02 Stock Portfolio.txt Loaded and verified 61 steps (254 keys). (61 steps, 254 keys, 304828 cycles)
    PASS line 4: f CLx => 0.00 (shown 0.00)
    PASS line 6: 100 ENTER => 100.00 (shown 100.00)
    PASS line 7: 25.58 R/S => 1.00 (shown 1.00)
    PASS line 9: .8 ENTER => 0.80 (shown 0.80)
    PASS line 10: 1.70 ENTER => 1.70 (shown 1.70)
    PASS line 11: 27.14 R/S => 6.34 (shown 6.34)
    PASS line 14: 200 ENTER => 200.00 (shown 200.00)
    PASS line 15: 30.14 R/S => 1.00 (shown 1.00)
    PASS line 17: 1.2 ENTER => 1.20 (shown 1.20)
    PASS line 18: 2.10 ENTER => 2.10 (shown 2.10)
    PASS line 19: 33.12 R/S => 10.74 (shown 10.74)
    PASS line 22: 50 ENTER => 50.00 (shown 50.00)
    PASS line 23: 89.78 R/S => 1.00 (shown 1.00)
    PASS line 25: 1.3 ENTER => 1.30 (shown 1.30)
    PASS line 26: 4.55 ENTER => 4.55 (shown 4.55)
    PASS line 27: 96.18 R/S => 6.95 (shown 6.95)
    PASS line 30: 500 ENTER => 500.00 (shown 500.00)
    PASS line 31: 65.14 R/S => 1.00 (shown warning: interval_init() called more than once
    PASS line 33: .6 ENTER => 0.60 (shown 0.60)
    PASS line 34: 3.50 ENTER => 3.50 (shown 3.50)
    PASS line 35: 64.38 R/S => -1.34 (shown -1.34)
    PASS line 38: g 7 48 R/S => 45,731.25 (shown 45,731.25)
    PASS line 40: R/S => 46,418.75 (shown 46,418.75)
    PASS line 42: R/S => 1.50 (shown 1.50)
    PASS line 44: R/S => 2,567.50 (shown 2,567.50)
    PASS line 46: R/S => 5.53 (shown 5.53)
    PASS line 48: R/S => 0.77 (shown 0.77)
    08 Homeowners Monthy.txt Loaded and verified 20 steps (87 keys). (20 steps, 87 keys, 107434 cycles)
    PASS line 7: 9.75 g i => 0.81 (shown 0.81)
    PASS line 8: 35 g n => 420.00 (shown 420.00)
    PASS line 9: 39000 STO 1 => 39,000.00 (shown 39,000.00)
    PASS line 10: 10 STO 2 => 10.00 (shown 10.00)
    PASS line 11: 25 STO 3 R/S => -376.30 (shown -376.30)
    PASS line 14: 10.5 g i R/S => -396.50 (shown -396.50)
    PASS line 17: 20 STO 2 R/S => -361.47 (shown -361.47)
    04 True Annual Growth.txt Loaded and verified 71 steps (290 keys). (71 steps, 290 keys, 347380 cycles)
    PASS line 5: f CLx => 0.00 (shown 0.00)
    PASS line 6: 7.011977 PMT => 7.01 (shown 7.01)
    PASS line 7: 9050 FV => 9,050.00 (shown 9,050.00)
    PASS line 8: .1 i => 0.10 (shown 0.10)
    PASS line 9: 2 n => 2.00 (shown 2.00)
    PASS line 10: 4150 PV => 4,150.00 (shown 4,150.00)
    PASS line 11: 1.011972 R/S => 4,150.06 (shown 4,150.06)
    PASS line 13: 2005 PV => 2,005.00 (shown 2,005.00)
    PASS line 14: 1.011973 R/S => 2,005.04 (shown 2,005.04)
    PASS line 16: 950 CHS PV => -950.00 (shown -950.00)
    PASS line 17: 1.011974 R/S => -950.03 (shown -950.03)
    PASS line 19: 3111 CHS PV => -3,111.00 (shown -3,111.00)
    PASS line 20: 1.011975 R/S => -3,111.02 (shown -3,111.02)
    PASS line 22: 2000 PV => 2,000.00 (shown 2,000.00)
    PASS line 23: 10.011975 R/S => 2,000.02 (shown 2,000.02)
    PASS line 25: 2005 PV => 2,005.00 (shown 2,005.00)
    PASS line 26: 1.011976 R/S => 2,005.01 (shown 2,005.01)
    PASS line 28: 1000 PV => 1,000.00 (shown 1,000.00)
    PASS line 29: 7.011976 R/S => 1,000.01 (shown 1,000.01)
