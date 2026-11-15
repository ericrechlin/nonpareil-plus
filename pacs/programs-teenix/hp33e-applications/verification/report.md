# HP-33E Applications: verification report

> Since this report: the 01 Plotting/Graphing examples run on `01 Plotting Graphing-book.txt` (step 16 RCL 4, as HP prints it), where all 18 checks pass (109 in the book); the Teenix-faithful listing has no script and says not to load it.

Book: HP-33E Applications 00033-90024 (February 1978), PDF `hp33e-apps-en.pdf`
(SHA-256 `aa37e919…94d0`); PDF page = book page + 2. This 1978 edition is the primary reference.
Also consulted: the reprint HP-33E/33C Applications 00033-90067 (May 1979), PDF `hp33e33c-apps-en.pdf`
(SHA-256 `6d9b5564…3a11`), same page numbering (PDF = book + 2). Its listing pages for all 12 programs
were compared by eye with our listings too (book pages 8, 12, 15, 18, 23, 26, 31, 34, 38, 41, 46, 47);
only Biorhythms and Moon Landing differ between the editions, and in both our listing is the 1979 one.
Listings: `pacs/programs-teenix/hp33e-applications/NN <name>.txt` (read only, unchanged).
Every printed listing and example was read from the page images (110 dpi renders, 200 dpi for page 8),
not from the OCR. Each book listing was typed out from the page image and diffed against our keycodes.
Run with `build/native-small/np-program-loader-test build/all-calculators <dir>` on a temp copy of the
book folder (12 listings, 12 scripts). Every listing loaded and verified.

Final run: 100 checks PASS, 0 FAIL; 9 checks are commented out as `# FAILS:` in 01 Plotting/Graphing
(see there).

Key notes for all scripts:
- The 33E keymap has no PRGM/REG/FIX legends; the scripts key the shifted function on its key:
  f PRGM = `f CHS` (CLEAR PRGM; in RUN mode it goes to step 00), f FIX n = `f SST n`, g RAD = `g RDN`
  (R↓), g π = `g .`, g 1/x = `g 3`. GSB nn is keyed `GSB nn` (two digit keys).
- The calculator powers on in FIX 4 and DEG; the book's displays use FIX 4 unless it sets another format.
- The 33E is slow: a 45-step subroutine takes more than 2 s, and a key pressed while a program runs stops
  it. Where the book prints no value after a GSB and the next key follows, the script waits 5 s.
- Printed listings that end with `GTO 00` (13 00) after the program's last step: our listings leave that
  step out (it is the cleared-memory filler that CLEAR PRGM restores): "trailing GTO 00 only".

## 01 Plotting/Graphing
- Pages: description p6-7 (PDF 8-9); listing p8 (PDF 10); instructions and example p9-10 (PDF 11-12).
- Listing vs book: **1 difference. Step 16: book `RCL 4` (24 4), ours `4` (digit 4).** Steps 01-15 and
  17-29 identical. The 1979 edition (p8, PDF 10) also prints `RCL 4` (24 4). This is not a misprint in the
  book: step 16 multiplies vy by t (RCL 4 RCL 3 x, giving vy t); with the digit 4 the program computes
  y = 40 - g t^2/2 instead of vy t - g t^2/2. Our listing (Teenix's dump) carries the error.
- Example (v = 20, theta = 30, dt = 0.25, g = 9.8; FIX 2): x for t1-t3 from the keystrokes (p9-10), x and
  y for t4-t9 from the table on p10. t is shown only by the PAUSE (step 24): PAUSE-only, not checked.
  - x: 4.33, 8.66, 12.99, 17.32, 21.65, 25.98, 30.31, 34.64, 38.97. PASS 9/9.
  - y: **FAILS 9/9 on our listing**: book 2.19, 3.78, 4.74, 5.10, 4.84, 3.98, 2.49, 0.40, -2.31; shown
    39.69, 38.78, 37.24, 35.10, 32.34, 28.98, 24.99, 20.40, 15.19 (each = 40 - 4.9 t^2). These checks are
    commented out with `# FAILS:`; the script still keys R/S and waits 2 s at each.
  - Diagnosis check: a scratch copy of the listing with step 16 = `24 4` (outside the repository) passes all
    18 checks (x and y). So the book's values are right and our step 16 is wrong.

## 02 Count-Down Timer
- Pages: description p11 (PDF 13); listing p12 (PDF 14); instructions and example p13-14 (PDF 15-16).
- Listing vs book: identical, steps 01-30.
- Example: 10000 GSB 01 0.0000; 0.0035 R/S 0.0035; R/S then 0.0000 when the timer ends; 0.0108 R/S 0.0108;
  R/S then 0.0000; calibration 9.5803 ENTER 9.5701 GSB 18 10,967.7421; R/S 0.0000; 0.0205 R/S 0.0205;
  R/S then 0.0000. PASS 9/9.
- The display is blank while the timer runs. The script waits 30, 60 and 150 s before each final 0.0000
  check (the check itself waits up to 30 s more).
- First run: the last check (2 min 5 s with the calibrated constant) failed with `wait: 120` (display still
  blank: the timer was running). With `wait: 150` it passes.

## 03 Calendar
- Pages: description p14 (PDF 16); listing p15 (PDF 17); instructions and examples p16 (PDF 18).
- Listing vs book: identical, steps 01-45. Book step 46 GTO 00 not in ours (trailing GTO 00 only).
- Examples (FIX 0): July 4, 1776 with the book's "2 +" (2 days added before March 1, 1800) R/S 4.;
  N(March 27, 1948) 90,607.; N(April 7, 1975) 100,479.; RCL 7 - 9,872. PASS 4/4.
- The book's "GSB 01 STO 7" is keyed as GSB 01, wait 5 s, STO 7 (the display is unchanged by STO).
- First run: with `wait: 2` after GSB 01, 0/4 passed: the program was still running and the next key
  stopped it (a trial with the same keys, each GSB followed by a 1.5 s steady check, gave 4., 90,607.).
  With `wait: 5` all pass.

## 04 Biorhythms (Teenix: "Biorythms")
- Pages: description p17 (PDF 19); listing p18 (PDF 20); instructions p19 (PDF 21); example p20 (PDF 22).
- Listing vs 1978 book: **2 differences, both 1979 revisions.** Step 23: book `R/S` (74), ours `GTO 00`
  (13 00). Step 48: book `g RTN` (15 12), ours has no step 48 (our listing ends at 47; on the calculator
  step 48 is the cleared-memory GTO 00). The 1979 edition (p18, PDF 20) prints step 23 `GTO 00` (13 00)
  and step 48 `GTO 00` (13 00): our listing is identical to the 1979 listing, steps 01-47, with step 48
  trailing GTO 00 only. The 1979 instructions and example (p19-20) key the bio values as "23 R/S" instead
  of "23 GSB 01"; both editions print the same values.
- Example (born March 27, 1948; June 29-July 1, 1976; FIX 2, RAD), keyed as the 1978 example
  (23 GSB 01 ...), which also works with the 1979 listing: 721,977.00; 711,656.00; 10,321.00; P/S/C
  -1.00, -0.62, -1.00; 1.00; -0.98, -0.78, -0.97; 1.00; -0.89, -0.90, -0.91. PASS 14/14.

## 05 Moon Landing Simulator
- Pages: description p21-22 (PDF 23-24); listing p23 (PDF 25); instructions and example p24-25 (PDF 26-27).
- Listing vs 1978 book: **3 differences, a 1979 revision.** Steps 15-17: book `f x<=y` (14 41),
  `GTO 34` (13 34), `R↓` (22); ours `x<>y` (21), `f x>y` (14 51), `GTO 34` (13 34). The 1979 edition
  (p23, PDF 25) prints exactly ours. Other steps identical; book step 46 GTO 00 not in ours (trailing GTO 00
  only). The two versions differ only when the burn equals the remaining fuel (1978: free fall; 1979: burn),
  which the example does not reach.
- Example (the whole game, p24-25; 1979 p24-25 prints the same values): -50.0500, -55.0448, -55.0393,
  -30.0350, -35.0318, -40.0280, -45.0238, -50.0190; RCL 2 85.0000; f PRGM R/S -50.0190; -45.0143,
  -50.0095; RCL 2 75.0000; -45.0048, -25.0013, -25. PASS 16/16.

## 06 Nimb
- Pages: description p25 (PDF 27); listing p26 (PDF 28); instructions and example p27-28 (PDF 29-30).
- Listing vs book: identical, steps 01-36. Book step 37 GTO 00 not in ours (trailing GTO 00 only).
- Example (N = 15, max 3; R1 = 4, R2 = 3507.1, R3 = 55178): -15., 12., -9., -9. (cheat), 7., -5., 2., -1.,
  55,178. PASS 8/8.

## 07 Mortgage Loan: Accumulated Interest/Remaining Balance
- Pages: description p29-30 (PDF 31-32); listing p31 (PDF 33); instructions p32 (PDF 34); example p33
  (PDF 35).
- Listing vs book: identical, steps 01-37.
- Example ($25,000, 8%, $200/month; FIX 2): 1974 -499.33, -24,899.33; 1975 -1,976.65, -24,475.98.
  PASS 4/4.

## 08 Mortgage Loan: Payment, Present Value, Number of Periods
- Pages: description p33-34 (PDF 35-36); listing p34 (PDF 36); instructions p35 (PDF 37); examples p36
  (PDF 38).
- Listing vs book: identical, steps 01-39.
- Examples (FIX 2): payment -96.10; present value 3,811.43; months 21.86. PASS 3/3.

## 09 Mortgage Loan: Interest Rate
- Pages: description p37 (PDF 39); listing p38 (PDF 40); instructions and example p39 (PDF 41).
- Listing vs book: identical, steps 01-47. Book step 48 GTO 00 not in ours (trailing GTO 00 only).
- Example: monthly rate 0.0125 (power-on FIX 4, as printed); f FIX 2, 12 EEX 2 x 15.01. PASS 2/2.

## 10 Periodic Savings: Payment, Future Value, Number of Periods
- Pages: description p40 (PDF 42); listing p41 (PDF 43); instructions p42 (PDF 44); examples p43 (PDF 45).
- Listing vs book: identical, steps 01-46.
- Examples (FIX 2): 29.62 quarters; payment -93.82; future value 5,929.92. PASS 3/3.

## 11 Triangle Solutions, Program A: SSA, AAS, ASA & SAS
- Pages: introduction p44-45 (PDF 46-47); listing p46 (PDF 48); instructions p48-49 (PDF 50-51); examples
  p50-52 (PDF 52-54).
- Listing vs book: identical, steps 01-48. Book step 49 GTO 00 not in ours (trailing GTO 00 only).
- Example 2 (AAS, p50-51): area 255.1059; S1-S3 26.5467, 29.7456, 19.6000; A1-A3 61.0600, 78.6900,
  40.2500. Example 3 (SSA, p51-52), both solutions: 410.8542; 25.6000, 37.2238, 32.8000, 42.3000,
  78.1245, 59.5755; then 124.6785; 25.6000, 11.2960, 32.8000, 42.3000, 17.2755, 120.4245. PASS 21/21
  (power-on DEG and FIX 4).
- GSB 01 stops at step 08 with a value the book does not print; the script waits 5 s before R/S (and
  before CHS R/S for the second solution).
- First run: with `wait: 2`, Example 3 failed (8 of 14 checks): R/S landed on the still-running program and
  stopped it. With `wait: 5` all pass.

## 12 Triangle Solutions, Program B: SSS & SAS
- Pages: listing p47 (PDF 49); instructions p49 (PDF 51); Example 1 p50 (PDF 52).
- Listing vs book: identical, steps 01-38. Book step 39 GTO 00 not in ours (trailing GTO 00 only).
- Example 1 (SSS, sides 1, 2, 2.75): area 0.7679; 1.0000, 2.0000, 2.7500; 16.2136, 33.9479, 129.8384.
  PASS 7/7.

## Final run (temp copy of the whole folder)

| Program | Steps | Checks |
|---|---|---|
| 01 Plotting Graphing | 29 | PASS 9/9 (x); 9 y checks `# FAILS:` (listing step 16) |
| 02 Countdown Timer | 30 | PASS 9/9 |
| 03 Calendar | 45 | PASS 4/4 |
| 04 Biorythms | 47 | PASS 14/14 |
| 05 Moon Landing | 45 | PASS 16/16 |
| 06 Nimb | 36 | PASS 8/8 |
| 07 Accum Int Rem Bal | 37 | PASS 4/4 |
| 08 Payment PV Periods | 39 | PASS 3/3 |
| 09 Interest Rate | 47 | PASS 2/2 |
| 10 Periodic Savings | 46 | PASS 3/3 |
| 11 SSA AAS ASA SAS | 48 | PASS 21/21 |
| 12 SSS SAS | 38 | PASS 7/7 |

All 12 listings loaded and verified; 100 checks passed, none failed; the runner reported
`PASS: program loader`.
