# HP-38E Real Estate (Teenix HP33re12): verification report

> Since this report: the emulated-38E faults described here (i with a payment, g ŷ,r, the key after IRR, RCL after √x in a running program) were the emulation of the 38E's ROM bank select, fixed in the emulator (doc/native/upstream-notes/spice-38e-bank-select.md). Every check that was commented out as "# FAILS" for them was restored and passes; none is disabled.

> Since this report: the 14 Exponential Curve Fit script (all 5 checks fail on the emulated 38E's g ŷ,r) is kept in `pending/` until the emulator is fixed, because a script with no active check fails the runner.

Teenix's archive is named HP33re12, but its dumps are HP-38E program memory. The six programs come from two HP books:
- Programs 11-14: HP-37E & HP-38E/38C Real Estate Applications, 00038-90024 Rev. C (printed 9/79), PDF `hp37e38e-realestate-en.pdf` (SHA-256 `626453102aadc3b0…`); PDF page = book page + 2. All four are there, as expected: the three depreciation programs in "Depreciation Calculations" (book pages 37-47) and the exponential curve fit in "Exponential Curve Fit" (book pages 48-51). Each is printed as an optional HP-38E program after the book's keystroke procedure for the same example.
- Programs 21-22: Real Estate II Applications, 00038-90051 Rev. B (printed 6/81), PDF `hp37e38e-realestate2-en.pdf` (SHA-256 `ba501757ab2028ad…`); PDF page = book page + 2. Both are in "Annual Property Cash Flow Analysis" (After-Tax Cash Flows, book pages 8-12; After-Tax Cash Flows With Multiple Mortgages, book pages 12-15).

Listings: `pacs/programs-teenix/hp38e-real-estate/*.txt` (read only, unchanged).
Run with `build/native-small/np-program-loader-test build/all-calculators <tmp copy of the folder>`. Every listing loads and verifies, and every active check passes (final log below). However, all five checks of 14 are commented out as `# FAILS:`. That leaves its script with no active check, and the test counts a script with zero checks as a failure, so **the folder run reports `FAIL: 14 Exponential Curve Fit.txt script: 0 of 0 checks passed.` and exits 1.**

Key notes for all scripts:
- The book's printed listings were read from the page images (110 dpi) and compared step by step, keycodes against keycodes.
- 38E key spellings: f ALL (CLEAR ALL) = `f CLx`, GTO nn = `g 7 nn`, f INTGR = `f ×`, g LAST x = `g ENTER`, 12÷ = `g i`, 12× = `g n` (Real Estate II prints 12÷ and 12× without the g key).
- The BEGIN/END switch: `switch: 1 1` = END (the power-on position), as the books' figures show for 21 and 22.
- `wait: 1` follows every check that is followed by more keys. Values shown only during PAUSE are not checked.
- Only the examples that use the programs are transcribed. The keystroke-only procedures for the same examples are not: straight line p37-38, declining balance p39-40 and partial year p42-43, SOYD p43-44 and partial year p46-47, and the curve fit p48-49.

## 11 Depreciation Declining (Declining Balance Method, HP-38E program)
- Pages: listing, registers and instructions 1-7 p41 (PDF 43); instructions 8-9 and example p42 (PDF 44).
- Listing vs book: identical, steps 01-26 (26 g GTO 15 ends the program; nothing printed after it).
- Example: 150% declining balance, $125,000, 25 years, first 3 years (1 STO 1, 150 ENTER, 25 ENTER 125000, R/S ...): 125,000.00, 7,500.00, 117,500.00, 7,050.00, 110,450.00, 6,627.00, 103,823.00. PASS 7/7. The year numbers 2.00 and 3.00 are PAUSE-only.

## 12 Depreciation SOY (Sum-of-the-Years'-Digits Method, HP-38E program)
- Pages: listing, registers and instructions p45 (PDF 47); example p46 (PDF 48).
- Listing vs book: identical, steps 01-27 (27 g GTO 01 ends the program).
- Example: $210,000, 25 years, years 1-2: 16,153.85, 193,846.15, 15,507.69, 178,338.46. PASS 4/4. The year numbers 1.00 and 2.00 are PAUSE-only.

## 13 Depreciation Straight (Straight Line Method, HP-38E program)
- Pages: listing, registers and instructions 1-4 p38 (PDF 40); instructions 5-7 and example p39 (PDF 41).
- Listing vs book: identical, steps 01-13 (13 g GTO 10 ends the program).
- Example: $125,000, 25 years, years 1-3 (125000 ENTER ENTER, 25 ENTER, 1 R/S, R/S ...): 5,000.00, 120,000.00, 115,000.00, 110,000.00. PASS 4/4.

## 14 Exponential Curve Fit
- Pages: description and procedure p48 (PDF 50); procedure, example data and keystroke solution p49 (PDF 51); listing, registers and instructions 1-6 p50 (PDF 52); instructions 7-8 and program example p51 (PDF 53).
- Listing vs book: identical, steps 01-26 (05 g GTO 00 is part of the program). Book step 27 = 25 7 00 g GTO 00 is not in our listing (trailing filler only).
- Example: prices 52 1/2, 55 1/4, 61 for years 1, 2, 4 (table on page 49), keyed as the book's keystrokes (f ALL; 52.5 ENTER 1 R/S; 55.25 ENTER 2 R/S; 61 ENTER 4 R/S; g GTO 06 R/S; R/S; R/S; R/S; 5 R/S). The book prints no display for the data entries.
- **FAILS (all 5 checks commented out; 0 active checks):** expected 1.00 (correlation), 49.96 (A), 0.05 (B), 0.05 (effective growth rate), 64.14 (year-5 estimate). The 38e shows 4.11, 0.001, Error 7, 0.00, 0.001.
  - The same listing and script with `model: 38c` (scratch copy) give 1.00, 49.96, 0.05, 0.05, 64.14: all printed values (PASS 5/5 on the 38C).
  - Cause: the program's results come from g ŷ,r (steps 06, 10, 13, 25), which is one of the known emulated-38E faults. After the same three data pairs keyed from the keyboard, g ŷ,r also misbehaves on the 38e (Error 6 here) and works on the 38c. The data registers after the data entry agree between the 38e and the 38c.

## 21 After Tax Cash Flows (After-Tax Cash Flows)
- Pages (Real Estate II): example 2b keystrokes and section intro p8 (PDF 10); listing and registers p9 (PDF 11); instructions and example 1 text p10 (PDF 12); example 1 keystrokes and example 2 p11 (PDF 13); example 2 keystrokes continued p12 (PDF 14).
- Listing vs book: identical, steps 01-35 (35 g GTO 21 ends the program; nothing printed after it).
- Example 1: $1,050,000 at 9.5%, payment $9,173.81, NOI $135,000, $1,200,000 at 150% over 35 years, tax 50%; END. 0.79, then ATCF1-10: 32,772.50, 31,134.63, 29,490.82, 27,833.74, 26,155.67, 24,448.40, 22,703.10, 20,910.39, 19,060.17, 17,141.58. PASS 11/11.
- Example 2: $700,000 at 9.5% for 20 years (PMT computed), NOI $94,829, $750,000 at 125% over 25 years, tax 48%. 0.79, then ATCF1-10: 20,678.84, 19,191.61, 17,691.11, 16,169.29, 14,617.65, 13,027.20, 11,388.29, 9,690.66, 7,923.30, 6,074.32. PASS 11/11. The computed payment is printed "-6524.92", without the digit separator the display shows (-6,524.92), so it is not checked; the ATCF values that follow depend on it.
- PASS 22/22 in all.
- First run: example 2 gave 85,677.66 ... -157,731.04. Diagnosis: the script pressed `.48 STO 2` only 1 s after PMT. The 240-period payment computation was still running, so the first keys were lost (R2 held 8.00, not 0.48). The fix was `wait: 5` after PMT; no key or value changed. (f CLEAR ALL does reset the program to step 00, so the example 1 state is not the cause: tested.)

## 22 After Tax Mult Mortgage (After-Tax Cash Flows With Multiple Mortgages)
- Pages (Real Estate II): listing 01-25 p12 (PDF 14); listing 26-48, registers and instructions 1-7 p13 (PDF 15); instructions 8-19 and example p14 (PDF 16); example continued p15 (PDF 17).
- Listing vs book: identical, steps 01-48 (nothing printed after step 48).
- Example: example 2 of page 11 solved with this program, one mortgage; END. The book's keystrokes: 49,311.08, -28,987.00, 39,473.68, then ATCF1-4: 20,679.30, 19,192.07, 17,691.56, 16,169.75. The book prints ":" after year 4; only the four printed values are checked. PASS 7/7.

## Final run log
    FAIL: 14 Exponential Curve Fit.txt script: 0 of 0 checks passed.
    12 Depreciation SOY.txt Loaded and verified 27 steps (116 keys). (27 steps, 116 keys, 141712 cycles)
    PASS line 10: R/S => 16,153.85 (shown 16,153.85)
    PASS line 12: R/S => 193,846.15 (shown 193,846.15)
    PASS line 14: R/S => 15,507.69 (shown 15,507.69)
    PASS line 16: R/S => 178,338.46 (shown 178,338.46)
    21 After Tax Cash Flows.txt Loaded and verified 35 steps (146 keys). (35 steps, 146 keys, 177172 cycles)
    PASS line 7: 9.5 g i => 0.79 (shown 0.79)
    PASS line 14: 35 R/S => 32,772.50 (shown 32,772.50)
    PASS line 16: R/S => 31,134.63 (shown 31,134.63)
    PASS line 18: R/S => 29,490.82 (shown 29,490.82)
    PASS line 20: R/S => 27,833.74 (shown 27,833.74)
    PASS line 22: R/S => 26,155.67 (shown 26,155.67)
    PASS line 24: R/S => 24,448.40 (shown 24,448.40)
    PASS line 26: R/S => 22,703.10 (shown 22,703.10)
    PASS line 28: R/S => 20,910.39 (shown 20,910.39)
    PASS line 30: R/S => 19,060.17 (shown 19,060.17)
    PASS line 32: R/S => 17,141.58 (shown 17,141.58)
    PASS line 38: 9.5 g i => 0.79 (shown 0.79)
    PASS line 48: 25 R/S => 20,678.84 (shown 20,678.84)
    PASS line 50: R/S => 19,191.61 (shown 19,191.61)
    PASS line 52: R/S => 17,691.11 (shown 17,691.11)
    PASS line 54: R/S => 16,169.29 (shown 16,169.29)
    PASS line 56: R/S => 14,617.65 (shown 14,617.65)
    PASS line 58: R/S => 13,027.20 (shown 13,027.20)
    PASS line 60: R/S => 11,388.29 (shown 11,388.29)
    PASS line 62: R/S => 9,690.66 (shown 9,690.66)
    PASS line 64: R/S => 7,923.30 (shown 7,923.30)
    PASS line 66: R/S => 6,074.32 (shown 6,074.32)
    13 Depreciation Straight.txt Loaded and verified 13 steps (69 keys). (13 steps, 69 keys, 86158 cycles)
    PASS line 8: 1 R/S => 5,000.00 (shown 5,000.00)
    PASS line 10: R/S => 120,000.00 (shown 120,000.00)
    PASS line 12: R/S => 115,000.00 (shown 115,000.00)
    PASS line 14: R/S => 110,000.00 (shown 110,000.00)
    14 Exponential Curve Fit.txt Loaded and verified 26 steps (115 keys). (26 steps, 115 keys, 140530 cycles)
    11 Depreciation Declining.txt Loaded and verified 26 steps (112 keys). (26 steps, 112 keys, 136984 cycles)
    PASS line 10: R/S => 125,000.00 (shown 125,000.00)
    PASS line 12: R/S => 7,500.00 (shown 7,500.00)
    PASS line 14: R/S => 117,500.00 (shown 117,500.00)
    PASS line 16: R/S => 7,050.00 (shown 7,050.00)
    PASS line 18: R/S => 110,450.00 (shown 110,450.00)
    PASS line 20: R/S => 6,627.00 (shown 6,627.00)
    PASS line 22: R/S => 103,823.00 (shown 103,823.00)
    22 After Tax Mult Mortgage.txt Loaded and verified 48 steps (218 keys). (48 steps, 218 keys, 262276 cycles)
    PASS line 9: .48 STO 2 − × => 49,311.08 (shown 49,311.08)
    PASS line 12: STO − 2 => -28,987.00 (shown -28,987.00)
    PASS line 17: STO 1 => 39,473.68 (shown 39,473.68)
    PASS line 21: R/S => 20,679.30 (shown 20,679.30)
    PASS line 23: R/S => 19,192.07 (shown 19,192.07)
    PASS line 25: R/S => 17,691.56 (shown 17,691.56)
    PASS line 27: R/S => 16,169.75 (shown 16,169.75)
