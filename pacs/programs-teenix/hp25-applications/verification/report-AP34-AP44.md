# HP-25 Applications Programs AP34-AP44 (Chapter 6 Statistics): verification report

Book: HP-25 Applications Programs 00025-90011 Rev. E 7/76 (`/tmp/np-teenix-15b/manuals/hp25-apps-en.pdf`, PDF page = book page + 4).
Listings: `pacs/programs-teenix/hp25-applications/HP25-APnn.txt` (read-only, not changed).
Scripts: `/tmp/np-teenix-15b/scripts/hp25/HP25-APnn.script`.
Runner: `build/native/np-program-loader-test build/all-calculators <tempdir>`, one fresh temp dir per program with only the .txt and .script.

Comparison was done by hand from page images (110 dpi, example data re-checked at 200 dpi), step by step against the CODE column. In every program the book's last printed step is `GTO 00` (13 00), which is not in our listing; that is the cleared-memory content the loader leaves after the listing, so it is not a difference.

Key notes for all scripts: the HP-25 keymap has no `PRGM`/`REG` legends, so f PRGM is written `#14 #32` (f CHS) and f REG (CLEAR REG) `#14 #33` (f EEX). Both were confirmed on the emulator (f EEX zeroes a stored register; f CHS in RUN mode returns to step 00 and keeps registers). f x-bar is `f x<>y` (keycode 14 21).

| Program | Book pages (PDF) | Listing vs book | Examples | Notes |
|---|---|---|---|---|
| AP34 Moments and Skewness | 103-104 (107-108) | identical, steps 01-44 (book 45 = GTO 00) | PASS 13/13 | x-bar 4.21, m2 1.39, m3 0.39, gamma1 0.24; also checks the count i after each R/S |
| AP35 Normal Distribution | 105-107 (109-111) | identical, steps 01-39 (book 40 = GTO 00) | PASS 4/4 | constants r, b1-b5 keyed from page 105 (10-digit values) |
| AP36 Inverse Normal Integral | 108-109 (112-113) | identical, steps 01-31 (book 32 = GTO 00) | PASS 2/2 | Q=0.12 -> 1.18, Q=0.05 -> 1.65; constants from page 108 |
| AP37 Factorial | 110-111 (114-115) | identical, steps 01-10 (book 11 = GTO 00) | PASS 2/2 | needed `wait: 1` after 5! (see below) |
| AP38 Permutation | 112-113 (116-117) | identical, steps 01-42 (book 43 = GTO 00) | PASS 2/2 | 43P3 74046.00, 73P4 26122320.00; book step 08 legend "f x>=y" = our "f X>Y?", same code 14 51 |
| AP39 Combination | 114-115 (118-119) | identical, steps 01-30 (book 31 = GTO 00) | PASS 2/2 | 73C4 1088430.00, 43C3 12341.00 |
| AP40 Random Number Generator | 116-117 (120-121) | identical, steps 01-07 (book 08 = GTO 00) | PASS 10/10 | seed 0.192743568; all ten printed values 0.14 0.76 0.15 0.35 0.62 0.54 0.62 0.91 0.48 0.24 reproduced |
| AP41 Chi-Square Evaluation | 118-120 (122-124) | identical, steps 01-26 (book has no trailing step printed beyond 26) | PASS 8/8 | chi^2 = 4.84 (RCL 1); also 0.00 after init and i after each pair |
| AP42 Paired t Statistic | 121-123 (125-127) | identical, steps 01-14 (book 15 = GTO 00) | PASS 7/7 | t -7.16, df 4.00 |
| AP43 t Statistic for Two Means | 124-126 (128-130) | identical, steps 01-45 (book 46 = GTO 00) | PASS 22/22 | t 1.73, x-bar 106.25 (RCL 2), y-bar 92.50 (f x-bar) |
| AP44 One Sample Test Statistics for the Mean | 127-128 (131-132) | identical, steps 01-16 (book 17 = GTO 00) | PASS 19/19 | book prints t = -.69, z = -.57; display shows -0.69, -0.57 (leading zero only, same value) |

No listing differences found in any of the 11 programs.

## Details / unusual points

- **AP37 Factorial, script timing (not a program problem).** First version of the script (`5 R/S => 120.00` immediately followed by `10 R/S => 3628800.00`) failed: shown `200009990952`. Diagnosis: the check for 120.00 matched while the program was still running (the display already shows 120.00 after step 10 RCL 0, before step 11 GTO 00 stops it). The next key `1` was then taken as the stop key and lost, so the program ran with n = 0 (never reaches n-1 = 1, loops forever; the string was the running display). Confirmed with a probe: after the match, pressing `1` left 120.00 on the display. Adding `wait: 1` after the 120.00 check fixes it; with that, 10! = 3628800.00 passes. Run separately from a fresh start, 3!, 6!, 9!, 10! also gave 6.00, 720.00, 362880.00, 3628800.00. The printed values were not changed.
- **AP44**: the only formatting difference is the book's omission of the leading zero (-.69, -.57); the HP-25 FIX 2 display shows -0.69 and -0.57. Same printed digits, no rounding involved.
- **AP41**: the book's KEYS column shows O_i `↑` (ENTER), E_i `R/S`; the script follows that. Our listing ends at 26 GTO 04 and the book listing table also ends there (no trailing GTO 00 printed).
- **AP43**: R4/R5 are not cleared by the program between the x and y samples; the book lists them as "Used", and the results are as printed.
- Other scripts' `f PRGM`: in this keymap the token `PRGM` is not a legend (the loader would report "key not on the 25"); this affects any script written with `f PRGM` literally. Not one of my programs, just a heads-up.
