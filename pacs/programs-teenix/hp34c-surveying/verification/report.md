# HP-34C Surveying Applications: verification report

> Since this report: the "34C 0x0f fault" was two things, both fixed. The listings lacked steps 106-112 because of our register map for Teenix's dumps (corrected: the dumps hold 0x00-0x0e and 0x10-0x1f), and the label search missed even registers below 0x10 because of an upstream emulation hack (fixed in src/proc_woodstock.c, c584934d). The listings were regenerated and every "# FAILS: 34C 0x0f fault" check was restored: all pass. 04 now runs on `04 Bearing Distance Intersections-book.txt` (step 51 ÷, page 29). 124 checks pass, none disabled.

Book: HP-34C Surveying Applications, 00034-90034 (August 1979), `hp34c-survey-en.pdf` (SHA-256 `1965a2c6a338a05d…`). PDF page = book page + 2.
Listings: `pacs/programs-teenix/hp34c-surveying/NN *.txt` (read only, unchanged). I compared each printed listing with ours step by step, reading the page images. The book prints three-key codes with commas ("25, 13, 11"), which I compared as `25 13 11`. I then also typed the printed codes into a file and diffed it against the listing mechanically (difflib alignment).
I ran the checks with `build/native-small/np-program-loader-test` on a temporary copy of the whole book folder. Every listing loads and verifies. 36 checks pass and no active check fails. The runner reports one FAIL, for 06, because that script has no active check (see below).

## The 34C 0x0f fault (known emulator fault; the core fix is tracked separately)
- **Every listing longer than 105 steps is missing the book's steps 106-112.** The steps after them are shifted down by 7, and the listing ends in 7 × `25 13 0` (h LBL 0). This affects 02, 04, 05, 06 and 07. 03 has 106 steps, and its step 106 reads `25 13 0` where the book prints h RTN `25 12`. This is recorded as "steps 106-112 missing (known emulator fault, 0x0f)".
- On the emulated 34C, GTO/GSB does not find a label placed at steps 106-112, 120-126 or 134-140; the result is Error 4, or execution resumes at the wrong step. My test was LBL A, GTO 1, padding, LBL 1: it works with LBL 1 at steps 8-105, 113-119 and 127-133, and fails in the blocks above. A scratch copy keyed from the book's own listing therefore also fails some examples: 02 examples 3-4, 04 throughout, and 06 from B onward.
- The scripts transcribe the book's keys and values as if the listing were right. A check that fails now keeps its keys active, and the check itself moves to the next line as `# FAILS: 34C 0x0f fault (shows …): => <book value>`, followed by `wait: 30` (the time a failing check takes, which keeps the later timing unchanged). To restore a check after the fix, join that comment back onto its `keys:` line and drop the `wait: 30`.
- Some checks in 04 and 05 match only because a value was left on the display after an Error 4. These are marked the same way, with the note "left over after Error 4, so not a real pass".

Notes that apply to all the scripts:
- The display is the 34C's power-on FIX 4, which is the format the book prints.
- Each script keys g DEG (`g A`) first, from step 1 of the instructions; the calculator powers on in DEG anyway.
- Keys: h SF = `h +`, h CF = `h *` (×), h F? is h ÷, and R↓ is `g GTO`, all per the 34C KML. The labels are `A` and `B`; `GSB 0` keys a single digit.
- A run whose result the book does not print is followed by `wait: 15`. On first runs, 03 example 2 and 05 example 1 failed because the next keys stopped a still-running GSB 2 or GSB 0. Its GSB 2 and GSB 0 searches take more than 2 s and 5 s. Only the waits were changed; no keys or values were changed.

## 01 Azimuth Bearing
- Pages: description and listing on book pages 4-5 (PDF 6-7); instructions and examples on page 6 (PDF 8).
- Listing vs book: identical, steps 001-038.
- Examples: example 1 (S 34 56 37 W) gives 214.5637; example 2 (162 15 32) gives 17.4428 with QD 2.0000. PASS 3/3.

## 02 Trav Inv Sideshots (Traverse, Inverse and Sideshots)
- Pages: description on book pages 7-9 (PDF 9-11); listing on pages 9-12 (PDF 11-14); instructions on pages 12-16 (PDF 14-18). Example 1 is on pages 16-17 (PDF 18-19), example 2 on page 18 (PDF 20), example 3 on page 19 (PDF 21), and example 4 on pages 19-20 (PDF 21-22).
- Listing vs book: steps 001-105 are identical. **Steps 106-112 are missing (known emulator fault, 0x0f).** These are the book's `+ x⇄y RCL 7 + RCL 1 + RCL (I)` (51, 21, 24 7, 51, 24 1, 51, 24 14 23). Our steps 106-133 are the book's 113-140, and our 134-140 are 7 × `25 13 0`.
- Examples: all four, from the printed keystrokes (48 checks).
  - 7 pass now: the bearing-to-azimuth results of GSB 1 in examples 1 and 2 (86.0223, 341.0117, 244.1319, 142.3309, 55.1217, 74.4360) and ΣHD 389.0700.
  - 41 are `# FAILS: 34C 0x0f fault`. These are every coordinate after A or B, the closure's area, error distance and error azimuth, and everything in examples 3-4.
- On a scratch copy keyed from the book's listing, examples 1 and 2 pass except the closure's error azimuth (x⇄y shows 100.0000). Examples 3-4 fail there because the GTO 9 at step 102 does not reach LBL 9 at step 114. The display also switches to SCI.

## 03 Trav Adjustment (Traverse Adjustment)
- Pages: description and listing on book pages 21-23 (PDF 23-25); instructions on pages 23-25 (PDF 25-27). Example 1 is on pages 25-26 (PDF 27-28); example 2 is on pages 26-27 (PDF 28-29).
- Listing vs book: steps 001-105 are identical. **Step 106: the book has h RTN `25 12`; ours has `25 13 0` (known emulator fault, 0x0f).** It is the last step, after RCL 0, and the examples are not affected.
- Examples: example 1 (compass rule) gives four adjusted points ending at 100.0000/500.0000. Example 2 (transit rule, open traverse) gives 107.1104/603.2333 and 203.0183/570.0680. PASS 12/12.
- First run: example 2 failed (R9 Σ|dep| held only the last course). The `wait: 2` after the unchecked GSB 2 was too short, and the next keys interrupted the program. Raising the wait fixed it; nothing else changed.

## 04 Bearing Distance Intersections (book title: Bearing-Bearing and Distance-Distance Intersections)
- Pages: description and listing on book pages 28-31 (PDF 30-33); instructions on pages 31-33 (PDF 33-35). Example 1 is on pages 33-34 (PDF 35-36); example 2 is on pages 34-35 (PDF 36-37).
- Listing vs book:
  - **Step 051: the book has ÷ `71`; ours has + `51`.** This is a genuine difference, separate from the fault. At 300 dpi the key glyph is the same one the book uses at step 008 for `2 ÷` (71). The routine computes a law-of-sines distance, D12·sin()·…/sin(), which needs ÷.
  - **Steps 106-112 are missing (known emulator fault, 0x0f)**: the book's 13 8, 14 6, 74, 21, 25 12, 25 13 7, 24 3. Our 126-132 are 7 × `25 13 0`.
- Examples: 20 checks.
  - 2 pass: AZ1 45.4550 (GSB 1) and AZ2 334.2930 (GSB 0).
  - 18 are `# FAILS: 34C 0x0f fault`. Two of them (R/S → 132.3770 in example 2) "match" only because that value was left over after Error 4.
- Even after the fault is fixed, the bearing-bearing results of example 1 are expected to differ with our listing because of step 051.

## 05 Offset Bearing Distance (book title: Offset and Bearing-Distance Intersections)
- Pages: description and listing on book pages 36-39 (PDF 38-41); instructions on pages 39-41 (PDF 41-43). Example 1 is on page 41 (PDF 43); example 2 is on page 42 (PDF 44).
- Listing vs book: steps 001-105 are identical. **Steps 106-112 are missing (known emulator fault, 0x0f)**: the book's 24 1, 41, 24 2, 24 0, 41, 13 8, 23 9. Our 119-125 are 7 × `25 13 0`.
- Examples: 19 checks.
  - 1 passes: the AZ1 50.0000 of GSB 0 in example 2.
  - 18 are `# FAILS: 34C 0x0f fault`. Two of them (R/S → 350.0000) "match" only because that value was left over after Error 4.
- On a book-listing scratch copy with long waits, example 1 passes. Example 2 passes when it is run first, but fails after example 1 (Error 2, Error 0).

## 06 Curve Solutions
- Pages: definitions and listing on book pages 43-47 (PDF 45-49); instructions on pages 47-48 (PDF 49-50); example on page 49 (PDF 51).
- Listing vs book: steps 001-105 are identical. **Steps 106-112 are missing (known emulator fault, 0x0f)**: the book's 24 0, 74, 71, 14 5, 14 6, 74, 24 1, inside LBL A. Our 167-173 are 7 × `25 13 0`.
- Example (R 100, L 150): 11 checks, **all `# FAILS: 34C 0x0f fault`. The script has no active check, so the runner reports "0 of 0 checks passed".** With our listing, A shows values near 1E23. On a book-listing scratch copy, A and the three R/S results pass (100.0000, 57.1745, 85.5637, 150.0000), and B gives Error 4 because LBL B is at step 123.

## 07 Horizontal Curve Layout
- Pages: description on book pages 50-52 (PDF 52-54); listing on pages 53-55 (PDF 55-57); instructions on pages 55-56 (PDF 57-58); example on page 57 (PDF 59).
- Listing vs book: steps 001-105 are identical. **Steps 106-112 are missing (known emulator fault, 0x0f)**: the book's 74, 21, 14 6, 25 12, 25 13 8, 24 4, 21, which are the ends of LBL 6 and LBL 8 (tangent and chord offsets). Our 113-119 are 7 × `25 13 0`.
- Example (PC deflections): R 458.3662, L 284.0000, PT, PC 785.3958 and PI 932.1200, then the angle, long chord and short chord at stations 8+00 and 9+00. The book prints PT as 1069.3958 without the digit separator that the display shows, so it is compared as 1,069.3958 (same digits). PASS 11/11. The example does not use the missing steps.

## Final run log (temporary copy of the whole folder)
    FAIL: 06 Curve Solutions.txt script: 0 of 0 checks passed.
    06 Curve Solutions.txt Loaded and verified 173 steps (672 keys). (173 steps, 672 keys, 1059504 cycles)
    02 Trav Inv Sideshots.txt Loaded and verified 140 steps (566 keys). (140 steps, 566 keys, 897112 cycles)
    PASS line 7: 86.0223 ENTER 1 GSB 1 => 86.0223 (shown 86.0223)
    PASS line 16: 18.5843 ENTER 4 GSB 1 => 341.0117 (shown 341.0117)
    PASS line 25: 64.1319 ENTER 3 GSB 1 => 244.1319 (shown 244.1319)
    PASS line 34: 37.2651 ENTER 2 GSB 1 => 142.3309 (shown 142.3309)
    PASS line 43: 100 ENTER 500 GSB 3 => 389.0700 (shown 389.0700)
    PASS line 60: 235.1217 GSB 1 => 55.1217 (shown 55.1217)
    PASS line 62: 160.2817 CHS GSB 1 => 74.4360 (shown 74.4360)
    03 Trav Adjustment.txt Loaded and verified 106 steps (426 keys). (106 steps, 426 keys, 682632 cycles)
    PASS line 11: 107.1482 ENTER 603.2529 A => 106.8724 (shown 106.8724)
    PASS line 13: R/S => 603.2399 (shown 603.2399)
    PASS line 15: 203.5657 ENTER 570.0939 A => 203.0183 (shown 203.0183)
    PASS line 17: R/S => 570.0680 (shown 570.0680)
    PASS line 19: 151.188 ENTER 461.6395 A => 150.3197 (shown 150.3197)
    PASS line 21: R/S => 461.5985 (shown 461.5985)
    PASS line 23: 101.0366 ENTER 500.049 A => 100.0000 (shown 100.0000)
    PASS line 25: R/S => 500.0000 (shown 500.0000)
    PASS line 38: 107.1482 ENTER 603.2529 B => 107.1104 (shown 107.1104)
    PASS line 40: R/S => 603.2333 (shown 603.2333)
    PASS line 42: 203.5657 ENTER 570.0939 B => 203.0183 (shown 203.0183)
    PASS line 44: R/S => 570.0680 (shown 570.0680)
    07 Horizontal Curve Layout.txt Loaded and verified 119 steps (474 keys). (119 steps, 474 keys, 756168 cycles)
    PASS line 7: 12.30 GSB 3 => 458.3662 (shown 458.3662)
    PASS line 9: 35.30 A => 284.0000 (shown 284.0000)
    PASS line 11: R/S => 1,069.3958 (shown 1,069.3958)
    PASS line 13: R/S => 785.3958 (shown 785.3958)
    PASS line 15: R/S => 932.1200 (shown 932.1200)
    PASS line 20: 800 B => 0.5446 (shown 0.5446)
    PASS line 22: R/S => 14.6036 (shown 14.6036)
    PASS line 24: R/S => 14.6036 (shown 14.6036)
    PASS line 26: 900 B => 7.0946 (shown 7.0946)
    PASS line 28: R/S => 114.3059 (shown 114.3059)
    PASS line 30: R/S => 99.8018 (shown 99.8018)
    01 Azimuth Bearing.txt Loaded and verified 38 steps (144 keys). (38 steps, 144 keys, 250608 cycles)
    PASS line 5: 34.5637 ENTER 3 A => 214.5637 (shown 214.5637)
    PASS line 8: 162.1532 B => 17.4428 (shown 17.4428)
    PASS line 10: R/S => 2.0000 (shown 2.0000)
    05 Offset Bearing Distance.txt Loaded and verified 125 steps (487 keys). (125 steps, 487 keys, 776084 cycles)
    PASS line 32: 300 STO 0 200 STO 1 350 STO 2 600 STO 3 50 ENTER 1 GSB 0 => 50.0000 (shown 50.0000)
    04 Bearing Distance Intersections.txt Loaded and verified 132 steps (509 keys). (132 steps, 509 keys, 809788 cycles)
    PASS line 6: 45.4550 GSB 1 => 45.4550 (shown 45.4550)
    PASS line 8: 25.3030 ENTER 4 GSB 0 => 334.2930 (shown 334.2930)
