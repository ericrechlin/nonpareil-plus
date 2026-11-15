# HP-34C Mathematics Applications: check against the book

> Since this report: the "34C 0x0f fault" was two things, both fixed: our register map for Teenix's dumps (they hold 0x00-0x0e and 0x10-0x1f, so steps 106-112 were never missing from the archive) and an upstream emulation hack in the 34C label search (c584934d). The listings were regenerated, every "# FAILS: 34C 0x0f fault" check was restored, and 01 now runs on `01 Linear Equations-book.txt` (step 59 ÷, page 6). 135 checks pass, none disabled.

**Book:** HP-34C Mathematics Applications, 00034-90032 Rev. C (June 1981), https://literature.hpcalc.org/community/hp34c-math-en.pdf (SHA-256 `ae53dd58…4dd9854`).
- PDF page = book page + 2.
- Every listing and example was read from the page images (110 dpi pages, 200-250 dpi crops wherever a digit or key glyph was in doubt), not from the OCR.

**Runner:** `build/native-small/np-program-loader-test build/all-calculators <dir>`.
- Each program ran in a temp directory with its `.txt`, its `.script` and four other listings of the book.
- The whole folder was then run once more (see "Final run").
- Every listing loaded and read back ("Loaded and verified N steps").

## Keys used on the HP-34C (from `nui/spice/34c/34c.kml`)
- f FIX = `f A`, f SCI = `f B`, g DEG = `g A`, g RAD = `g B` (code 15 12), g →H = `g 6`, h π = `h .`.
- Digit keys show as the digit in a code: f SIN = 14 7, f LN = 14 1, g →P = 15 4, g x² = 15 3.
- The display shows thousands separators (`2,402.0000`), compared as shown.
- **Timing:**
  - A key pressed while a program runs stops it. Where the book prints no value after an A or B, the script waits before the next key.
  - Long runs (Base Conversions; Triangle SSA) get a long `wait:` and then a separate `keys:  => value` line.

## Known 34C emulator fault (0x0f)
- The emulated 34C loses program steps 106-112 (the firmware skips register 0x0f). Every listing over 105 steps is missing HP's steps 106-112, the later steps shift down by 7, and the listing ends in seven `25 13 0` padding steps.
- Labels at 120-126 and 134-140 are not found either (Error 4).
- **Affected here:** 06, 09, 10, recorded below as "steps 106-112 missing (known 34C emulator fault)".
- Their scripts follow the book's keys and values as if the listing were right. Checks that fail now are commented `# FAILS: 34C 0x0f fault`, keys included; they are to be rerun after the fix.
- Teenix's `.pgf` register 0x0f holds exactly the book's steps 106-112 (low byte first), e.g. Base Conversions `bc af 4f cb bf 4f cb` = EEX 4 + EEX 4 − INT. Triangle and Complex match the printed steps likewise.

## Per program

**01 Linear Equations**
- **Pages:** 4-8 (PDF 6-10). Listing p.5-6, instructions p.7, example p.8.
- **Listing vs book: 1 difference.** Step 59: book `71` (key ÷), ours `51` (+). Teenix's dump has + (byte `bf`), but x_i = det(i)/Det needs ÷. Steps 1-58 and 60-80 are identical.
- **Examples:** p.8.
  - 2/2 active PASS: Det 2,402.0000 and the b input 40.0000.
  - x1/x2/x3 (7.8601, 4.2298, 6.1615) FAIL on this listing: they show 21,282.0000, 12,562.0000 and 17,202.0000 (det(i) + Det). They are commented `# FAILS`.
  - A scratch copy with step 59 = 71 passes all 5.

**02 Determinant and Inverse**
- **Pages:** 9-13 (PDF 11-15). Listing p.10-11, instructions p.12, example p.13.
- **Listing vs book:** identical, 01-97.
- **Examples:** PASS 10/10: Det 4,598.0000, then the nine inverse elements 0.0483 … 0.0289.

**03 Numerical Integration**
- **Pages:** 14-17 (PDF 16-19). Listing p.15-16, instructions p.16, example p.17.
- **Listing vs book:** identical, 01-59.
- **Examples:** PASS 12/12: trapezoidal 16.68, Simpson 16.58 (FIX 2).
  - Also checked: h 0.25 and j 0.00-8.00. These are instruction-table outputs, not printed in the example.
  - f(x_j) values come from the book's table.

**04 Differential Equations 1st**
- **Pages:** 18-27 (PDF 20-29). Listing p.20-21, instructions p.23-24, Example 1 p.26.
- **Listing vs book: steps 02-09 differ (book 002-010).**
  - Book: `23 0, 15 22, 2, 23 71 0, 15 22, 23 2, 15 22, 23 1, 74` (STO 0, R↓, 2, STO÷0, R↓, STO 2, R↓, STO 1, R/S).
  - Ours: `2, 71, 23 0, 15 22, 23 2, 15 22, 23 1, 74`.
  - Ours is one step shorter with the same effect: R0 = h/2, R2 = y0, R1 = x0, and it stops showing x0.
  - After that, book n = ours n-1 and the steps are identical through book 060 / our 59.
  - Book step 016 is printed `24 1` beside key RCL 2. Ours (step 15) is `24 2`, matching the key and the logic (y + c1/2), so the book's code is a misprint.
  - LBL 0 (the user-function slot) is book 057, ours 56.
- **Examples:** the program needs the user's function.
  - `04 Differential Equations 1st-example.txt` keys the book's Example 1 function after LBL 0 as steps 57-73 (17 steps, ending at book 074 = 15 11).
  - PASS 7/7 (FIX 2): x0 1.00; x1 1.50, y1 2.06; x2 2.00, y2 2.78; x3 2.50, y3 3.28.
  - The plain listing has no script.

**04 Differential Equations 2nd**
- **Pages:** 18-27 (PDF 20-29). Listing p.21-22, instructions p.24-25, Example 2 p.27.
- **Listing vs book: steps 02-05 differ (book 002-006).**
  - Book: `23 0, 15 22, 2, 23 71 0, 15 22`. Ours: `2, 71, 23 0, 15 22`.
  - This is the same equivalent, one-step-shorter start as the 1st-order program.
  - After that, book n = ours n-1, identical through book 091 / our 90.
  - LBL 0 is book 088, ours 87.
- **Examples:**
  - `04 Differential Equations 2nd-example.txt` keys the Example 2 function after LBL 0 as steps 88-99 (12 steps, ending at book 100 = 71).
  - PASS 7/7 (FIX 4): 0.0000; x1 0.1000, y1 0.0002; x2 0.2000, y2 0.0013; x3 0.3000, y3 0.0046.
  - The plain listing has no script.

**05 Vector Operations**
- **Pages:** 28-32 (PDF 30-34). Listing p.29-30, instructions p.31, examples p.32.
- **Listing vs book:** identical, 01-88. The book prints step number "028-" for 020; its code 24 2 matches ours.
- **Examples:** PASS 17/17.
  - Example 1 (10 checks): 2.00, 3.00; sum 5.00/8.00/-2.00; dot product 13.00; cross product -26.00/14.00/-9.00; angle 67.16.
  - Example 2 (7 checks): 1.10, 1.24; sum 2.34/5.17/7.43; V3 input 0.07; (V1+V2)·V3 4.40.

**06 Triangle Solutions**
- **Pages:** 33-40 (PDF 35-42). Listing p.34-36, instructions p.36-38, examples p.39-40.
- **Listing vs book: steps 106-112 missing (known 34C emulator fault).**
  - The missing steps are `23 4, 24 2, 51, 13 9, 23 6, 14 7, 61`, in the area routine LBL 0.
  - Ours 001-105 = book 001-105; ours 106-120 = book 113-127; both identical.
  - Ours 121-127 are padding `25 13 0`. No other difference.
- **Examples:**
  - 4 active checks PASS: inputs 171.63, 98.20, 25.60, 32.80.
  - 18 result checks are `# FAILS: 34C 0x0f fault`:
    - Example 1 (SAS): area 25,256.21; RCL 4/5/6 27.83, 363.91, 53.97.
    - Example 2 (SSA): RCL 0-6 410.85, 25.60, 78.12, 32.80, 42.30, 37.22, 59.58; A 124.68; RCL 1-6 25.60, 17.28, 32.80, 42.30, 11.30, 120.42.
  - Now: GSB 4 shows 2,387.97 and A gives Error 4.
  - A scratch copy with book steps 106-112 in place passes all 22.

**07 Coordinate Transformation**
- **Pages:** 41-45 (PDF 43-47). Listing p.43, instructions p.44, example p.45.
- **Listing vs book:** identical, 01-42.
- **Examples:** PASS 10/10: 7.0000, 1.0000; -9.2622/17.0649; -10.6921/5.4479; 4.5569/11.1461; back to the old system 11.0401/-5.9818.

**08 Circle Determined**
- **Pages:** 46-49 (PDF 48-51). Listing p.46-48, instructions p.48, example p.49.
- **Listing vs book:** identical, 01-84.
- **Examples:** PASS 5/5: 1.00, Det -94.10, x0 6.45, y0 -2.08, r 6.26.

**09 Complex Operations**
- **Pages:** 50-58 (PDF 52-60). Listing p.52-54, instructions p.54-56, examples p.56-58.
- **Listing vs book: steps 106-112 missing (known 34C emulator fault).**
  - The missing steps are `23 14 23, 15 22, 25 13 6, 13 8, 74, 15 23, 22 5`, the loop that shows each n-th root.
  - Ours 001-105 are identical to the book. The book prints step numbers 044 for 004 and 092 for 097; the codes match ours.
  - Ours 106-122 = book 113-129, identical. Ours 123-129 are padding.
- **Examples:**
  - 24 active checks PASS: examples 1-5, 7 and 8 (add, subtract, multiply, divide, 1/z, z^n, 1/z², e^z, reciprocal, multiply).
  - Example 6 (cube roots of 8: 8.0000; 2.0000/0.0000; -1.0000/1.7321; -1.0000/-1.7321) is `# FAILS: 34C 0x0f fault` (7 checks). Now B shows 3.0000, then 2,980.9580 ….
  - A scratch copy with the steps in place also fails on this emulator: its LBL 7 (122) and LBL 1 (126) are not found.

**10 Base Conversions**
- **Pages:** 59-64 (PDF 61-66). Listing p.61-63, instructions p.63, examples p.64.
- **Listing vs book: steps 106-112 missing (known 34C emulator fault).**
  - The missing steps are `33, 4, 51, 33, 4, 41, 25 32` (EEX 4 + EEX 4 − INT, in LBL 7).
  - Ours 001-105 identical; ours 106-114 = book 113-121, identical.
  - The book prints `25, 51, 00` at step 117 for h SF 0, a misprint (step 120 shows `25, 51, 0`).
  - Ours 115-121 are padding.
- **Examples:**
  - 1 active check PASS: 8. after 8 ENTER 10 GSB 0.
  - 8 checks are `# FAILS: 34C 0x0f fault`: 65,501.; 177,777.; 0.226277543; 10.00000000; 11.00100100; 8.000000000; 1.130000-14; 1.302141 25.
  - Now GSB 5 (LBL 5 at our step 107) gives Error 4, and a later keyboard GSB 0 finds the padding LBL 0 at step 115 (shows 2.000000000).
  - A scratch copy with book steps 106-112 in place passes all 9 (wait: 120 per conversion).

## First-run failures and diagnosis
- **01 step 59:** a genuine Teenix difference (see above), not keys or timing.
- **03:** GSB 1 was pressed while the last B was still running (it searches for LBL B). The display showed "1." and later values were wrong. Checking each B's j output makes every key wait for the stopped display; all 12 checks then pass.
- **06:** GSB 5 (SSA) needs 15-20 emulated seconds before it flashes "2". With wait 5 or 15, R/S stopped it early (R0 and R6 not yet stored), so the script uses wait: 30. The flashing "2" is a PAUSE loop and is not checked.
- **10:** on the restored copy, conversions were still running (blank display) after 30 s, so the script uses wait: 120 and a separate check line.

## Final run
- Whole folder (minus `verification/`) copied to a temp dir: exit 0, `PASS: program loader`, 13 listings loaded and verified.
- **99/99 active checks PASS:** 01 2, 02 10, 03 12, 04-1st-ex 7, 04-2nd-ex 7, 05 17, 06 4, 07 10, 08 5, 09 24, 10 1.
- **Commented `# FAILS`:** 01 3 (Teenix's dump); 06 18, 09 7, 10 8 (34C 0x0f fault).
