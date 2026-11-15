# HP-34C Statistics Applications: check against the book

> Since this report: the "34C 0x0f fault" was two things, both fixed: our register map for Teenix's dumps and an upstream emulation hack in the 34C label search (c584934d). The listings were regenerated, every "# FAILS: 34C 0x0f fault" check was restored (including 100!, which now passes), and 08 now runs on `08 t Statistic-book.txt` (step 48 ÷, page 46). 123 checks pass; the one disabled check is the book's own `30.00` display in 06.

**Book:** HP-34C Statistics Applications, 00034-90033 Rev. D (March 1982), https://literature.hpcalc.org/community/hp34c-stat-en.pdf (SHA-256 `58d50957…3d5e4d98`).
- PDF page = book page + 2.
- Read from the page images, with high-resolution crops for every example.

**Runner and conventions:** as in the Mathematics report.
- f CLEAR REG = `f EEX`; g Σ− = `g R/S`; h SF n = `h + n`; f SCI = `f B`; f FIX = `f A`.
- SCI values are written as the book prints them (`1.99 -01`).
- An A or B whose display the book doesn't print is followed by `wait: 10`. A B that integrates (f ∫) gets `wait: 120` or `wait: 600` and a separate `keys:  => value` line.

**Known 34C emulator fault (0x0f):** as described in the Mathematics report. Affected here: 01 and 02.

## Per program

**01 Basic Statistics**
- **Pages:** 4-11 (PDF 6-13). Listing p.5-7, instructions p.8-9, examples p.10-11.
- **Listing vs book: steps 106-112 missing (known 34C emulator fault).**
  - The missing steps are `71, 23 .0, 74, 24 0, 31, 21, 1`.
  - Ours 001-105 identical; ours 106-117 = book 113-124, identical; ours 118-124 are padding.
- **Examples:** data from the book's tables.
  - 24 active checks PASS:
    - Example 1: 1.0000, 2.0000, 1.0000, n 7.0000; x̄ 50.5714, ȳ 68.7143; s_x 18.5010, s'_x 17.1286; s_y 19.9976, s'_y 18.5142; V_x 36.5838, V_y 29.1026.
    - Example 2: 1.0000, 5.0000, 1.0000, Σf 13.0000; 4.5231, 13.1615, 0.4494, 0.4317, 1.1087, 1.0652, 9.9348, 8.4238.
  - 6 checks are `# FAILS: 34C 0x0f fault`: s_xy, s'_xy, r in both examples (-354.1429/-303.5510/-0.9572; -0.3065/-0.2830/-0.6153).
  - Now GSB 5 shows -2,130.8571 and R/S gives Error 0. Our LBL 6 is at step 110.
  - A scratch copy with book steps 106-112 in place passes all 30.

**02 Fact Perm Combin**
- **Pages:** 12-16 (PDF 14-18). Listing p.13-15, instructions p.15, examples p.16.
- **Listing vs book: steps 106-112 missing (known 34C emulator fault).**
  - The missing steps are `51, 25 0, 71, 24 0, 61, 23 0, 22 0`.
  - Ours 001-105 identical; ours 106-111 = book 113-118, identical; ours 112-118 are padding.
- **Examples:**
  - 5 active checks PASS: 5! 120.0000000; 69! 1.711224 98; 70! 1.197857069, then 100.; ₂₇P₅ 9,687,600.
  - 3 checks are `# FAILS: 34C 0x0f fault`: 100! 9.332622518 and exponent 157, and ₇₃C₄ 1,088,430.
    - Now 100! shows 1.886490725, and GSB 1 gives Error 4.
    - A restored scratch copy gives Error 2 for 100!: its GTO 7 search wraps round memory about 31 times, so this is not confirmed passing. Rerun after the fix.
  - The book prints "157" without a point (it prints "100." for the same step with 70!); the check uses `157.`.
  - 100! runs longer than 30 s, so the script uses wait: 120.

**03 Moment Skew Kurtosis**
- **Pages:** 17-23 (PDF 19-25). Listing p.18-20, instructions p.20-21, examples p.22-23.
- **Listing vs book:** identical, 01-99.
- **Examples:** PASS 20/20.
  - Ungrouped: 1.0000, 2.0000, 1.0000, n 9.0000; x̄ 4.2111; m2 1.3899, m3 0.3864, m4 5.4894; γ1 0.2358, γ2 2.8417.
  - Grouped: 1.0000, 2.0000, 1.0000, m 5.0000; 3.1333; 1.9822, 2.1381, 11.0479; 0.7661, 2.8117.

**04 Norm Distribution**
- **Pages:** 24-29 (PDF 26-31). Listing p.26, instructions p.28, Example 1 p.29.
- **Listing vs book:** identical, 01-27.
- **Examples:** PASS 4/4 (SCI 2): f(1.18) 1.99 -01, Q(1.18) 1.19 -01, Q(-2.28) 9.89 -01, f(-2.28) 2.97 -02.
  - First run: B (integration) runs past 30 s and showed "0000,0.0,0" mid-run, so it uses wait: 120 and a separate check.

**04 Inv Norm Distribution**
- **Pages:** 24-29 (PDF 26-31). Listing p.26-27, instructions p.28, Example 2 p.29.
- **Listing vs book:** identical, 01-52.
- **Examples:** PASS 2/2: 1.1751 and -1.6452. Constants c0-d3 are taken from the keystrokes.

**05 Chi Square Dist**
- **Pages:** 30-33 (PDF 32-35). Listing p.31-32, instructions and examples p.33.
- **Listing vs book:** identical, 01-59.
- **Examples:** PASS 5/5: 1.53 -02, 2.51 -02, 5.72 -02, 2.24 -01, 9.50 -01. B uses wait: 120.

**06 t Distribution**
- **Pages:** 34-38 (PDF 36-40). Listing p.35-37, instructions p.37, examples p.38.
- **Listing vs book:** identical, 01-100.
- **Examples:** PASS 3/3: 4.37 -02, 9.75 -01, 4.51 -02. B runs over 150 s, so it uses wait: 600.
  - The book's `30.00` after `30 ENTER` (in SCI 2, which the example sets) cannot match: the display shows `3.00 01`.
  - That check is commented `# FAILS` as a book display misprint, and the keys are kept.

**07 F Distribution**
- **Pages:** 39-43 (PDF 41-45). Listing p.40-42, instructions p.42, examples p.43.
- **Listing vs book:** identical, 01-96. The book prints "13,11" at step 089 with a comma; the code matches.
- **Examples:** PASS 2/2: 4.99 -02, 9.99 -02 (wait: 600).

**08 t Statistic**
- **Pages:** 44-50 (PDF 46-52). Listing p.45-47, instructions p.47-49, examples p.49-50.
- **Listing vs book: 1 difference.** Step 48: book `71` (key ÷), ours `41` (−). Teenix's dump byte is `af` (−). Others identical.
- **Examples:** data from the book's tables.
  - 12 active checks PASS:
    - Example 1: 1.0000, 2.0000, 1.0000, 5.0000; D̄ -3.2000, s_D 1.0000, t -7.1554, df 4.0000.
    - Example 2: 2.0000, 8.0000, 0.0000, 10.0000.
  - Example 2's t 1.7316 and df 16.0000 FAIL (GSB 2 gives Error 0, R/S shows -38,806.4688). They are commented `# FAILS`.
  - A scratch copy with step 48 = 71 passes all 14.

**09 Chi Square Eval**
- **Pages:** 51-55 (PDF 53-57). Listing p.52, instructions p.53-54, examples p.54-55.
- **Listing vs book:** identical, 01-39.
- **Examples:** PASS 9/9: 5.0000, 4.0000, 6.0000, χ² 4.8444; 3.0000, 2.0000, 6.0000, χ² 5.0000, E 20.0000.

**10 Contingency Table**
- **Pages:** 56-62 (PDF 58-64). Listing p.57-59, instructions p.59-61, examples p.61-62.
- **Listing vs book:** identical, 01-99.
- **Examples:** PASS 26/26.
  - Example 1: 0.0000 … χ² 0.0221, C 0.0276, R1 11, R2 18, T 29.
  - Example 2: 0.0000 … χ² 3.3574, C 0.0692, R1-R3 210, 194, 293, T 697.

## First-run failures and diagnosis
- **01:** A or B entries the book doesn't display were followed by wait 1 or 3. The next key stopped a still-running B (B runs several seconds), giving wrong Σx sums and "1." displays. wait: 10 fixes it.
- **Integration programs (04 Norm, 05, 06, 07):** B ran past the 30 s check window, so they use long waits and separate check lines.
- **08 step 48:** a genuine Teenix difference (see above).

## Final run
- Whole folder copied to a temp dir: exit 0, `PASS: program loader`, 11 listings loaded and verified.
- **112/112 active checks PASS:** 01 24, 02 5, 03 20, 04 Norm 4, 04 Inv 2, 05 5, 06 3, 07 2, 08 12, 09 9, 10 26.
- **Commented `# FAILS`:** 01 6 and 02 3 (34C 0x0f fault); 06 1 (book's 30.00); 08 2 (Teenix's dump, step 48).
