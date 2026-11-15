# HP-33E Mathematics Applications: verification report

> Since this report: Newton's Method no longer has a hand-made `-example` listing. `10 Newtons Method.script` keys the book's f(x) (f TAN, f LASTx, -, RCL 7, -, GTO 45) into steps 25-30 of the plain listing in PRGM mode (GTO 24, the PRGM switch, the keys, RUN), as the book's instructions on page 32 do, so every listing in this book is a pure conversion. Its three checks pass as before.

Book: HP-33E Mathematics Applications 00033-90030 (February 1978), PDF `hp33e-math-en.pdf`
(SHA-256 `955a9525…b3e0`); PDF page = book page + 2.
Listings: `pacs/programs-teenix/hp33e-mathematics/NN <name>.txt` (read only, unchanged).
Every printed listing and example was read from the page images (110 dpi renders), not from the OCR.
Each book listing was typed out from the page image and diffed against our keycodes.
Run with `build/native-small/np-program-loader-test build/all-calculators <dir>` on a temp copy of the
book folder (15 listings + 1 `-example` listing, 15 scripts). Every listing loaded and verified.

Final run: 75 checks PASS, 0 FAIL. Listing comparison: all 15 identical to the book (apart from the
trailing GTO 00 step and Newton's user-function space).

Key notes for all scripts:
- The 33E keymap has no PRGM/REG/FIX legends; the scripts key the shifted function on its key:
  f PRGM = `f CHS` (CLEAR PRGM; in RUN mode it goes to step 00), f REG = `f EEX`, f FIX n = `f SST n`,
  f sqrt = `f 0`, g RAD = `g RDN` (R↓), g π = `g .`, g 1/x = `g 3`, g ->P = `g 4`.
- The calculator powers on in FIX 4 and DEG; the book's displays use FIX 4 unless it sets another format.
- The 33E is slow and a key pressed while a program runs stops it. Where the book keys more input right
  after an R/S or GSB whose display it does not print, the script splits the line and waits 3-5 s.
- Printed listings that end with `GTO 00` (13 00) after the program's last step: our listings leave that
  step out (it is the cleared-memory filler that CLEAR PRGM restores): "trailing GTO 00 only".

## 01 Quadratic Equation
- Pages: description p4 (PDF 6); listing p5 (PDF 7); instructions and examples p6 (PDF 8).
- Listing vs book: identical, steps 01-35. Book step 36 GTO 00 not in ours (trailing GTO 00 only).
- Examples: x1, x2 = -3.0000, 2.0000; -1.0000, 0.3333; u, v = 0.7500, 1.3919. PASS 6/6. D is shown only by
  the PAUSE at step 15 (PAUSE-only, not checked).

## 02 Complex Arithmetic (+, -, x, /)
- Pages: description p7 (PDF 9); listing p8 (PDF 10); instructions p9 (PDF 11); examples p9-10 (PDF 11-12).
- Listing vs book: identical, steps 01-31. Book step 32 GTO 00 not in ours (trailing GTO 00 only).
- Examples: -1.4000, 5.6000; 0.2453, 0.6415; chained 3.6121, 7.1577. PASS 6/6. The chain's intermediate
  GSB 05 and GSB 11 print no value; the script waits 5 s after each.

## 03 Complex Functions (|z|, z^n, z^(1/n))
- Pages: description p10 (PDF 12); listing p11 (PDF 13); instructions p12 (PDF 14); examples p12-13
  (PDF 14-15).
- Listing vs book: identical, steps 01-39. Book step 40 GTO 00 not in ours (trailing GTO 00 only).
- Examples: |12 - 5i| 13.0000; (6 - i)^2 35.0000, -12.0000; 1/(2 + 5i) 0.0690, -0.1724; sqrt(3 + 4i)
  2.0000, 1.0000, -2.0000, -1.0000. PASS 9/9.

## 04 Determinant and Inverse of a 2 x 2 Matrix
- Pages: description p13 (PDF 15); listing p14 (PDF 16); instructions and example p15 (PDF 17).
- Listing vs book: identical, steps 01-26. Book step 27 GTO 00 not in ours (trailing GTO 00 only).
- Example: -20.0000; 0.2000, 0.1000, 0.2000, -0.1500. PASS 5/5.

## 05 Simultaneous Equations in Two Unknowns
- Pages: description and listing p16 (PDF 18); instructions and example p17 (PDF 19).
- Listing vs book: identical, steps 01-26. Book step 27 GTO 00 not in ours (trailing GTO 00 only).
- Example: x = 3.5455, y = 1.9091. PASS 2/2.

## 06 Number in Base b to Number in Base 10
- Pages: description and listing p18 (PDF 20); instructions and examples p19 (PDF 21).
- Listing vs book: identical, steps 01-27.
- Examples: 1777 (base 8) 1,023.0000; 143.2044 (base 5) integer part 48.0000, fraction 0.4384. PASS 3/3.
  The book's lines "7 R/S 7 R/S" etc. are split, with 3 s after each R/S whose display is not printed.

## 07 Number in Base 10 to Number in Base b
- Pages: description p20 (PDF 22); listing p21 (PDF 23); instructions and examples p22 (PDF 24).
- Listing vs book: identical, steps 01-39.
- Examples (FIX 9): 67.32 to base 16, R/S, RCL 3 403.0501140; pi to base 2, R/S, RCL 3 11.00100100.
  PASS 2/2. The successive approximations the book marks "(Pause)" are PAUSE-only and not checked.
- The program runs until the user presses R/S. Probes on the emulator: R3 shows 403.0501140 after about
  300 s (403.0501070 at 150 s; unchanged at 600 and 1200 s) and 11.00100100 within 60 s (unchanged at
  600 s). The script waits 400 s and 150 s before R/S.
- First run: RCL 3 keyed 0.2 s after the stopping R/S was lost (display `3.`), 0/2. With `wait: 2` between
  R/S and RCL 3, both pass.

## 08 Vector Cross Product
- Pages: description and listing p23 (PDF 25); instructions and example p24 (PDF 26).
- Listing vs book: identical, steps 01-23. Book step 24 GTO 00 not in ours (trailing GTO 00 only).
- Example (FIX 2): -26.00, 14.00, -9.00. PASS 3/3.

## 09 Angle Between, Norm, and Dot Product of Vectors
- Pages: description p25 (PDF 27); listing and instructions p26 (PDF 28); example p27 (PDF 29).
- Listing vs book: identical, steps 01-19. Book step 20 GTO 00 not in ours (trailing GTO 00 only).
- Example: |a| 5.7446, |b| 5.8310, a.b 13.0000, angle 67.1635 (DEG). PASS 4/4. 3 s waits after each data R/S.

## 10 Newton's Method Solution to f(x) = 0
- Pages: description p28-29 (PDF 30-31); listing p30 (PDF 32); instructions and example p31-32
  (PDF 33-34).
- Listing vs book: identical, steps 01-24 and 45-49. Steps 25-44 are the user-function space: blank in the
  book, `GTO 00` (13 00) in ours (the cleared-memory state the book's instructions start from).
- `10 Newtons Method.txt` has no script (no user function in it).
- `10 Newtons Method-example.txt` (hand-made, as the HP-25 AP25 example): steps 25-30 hold the book's
  example function from p32: `f TAN` 14 9, `f LASTx` 14 73, `-` 41, `RCL 7` 24 7, `-` 41, `GTO 45`
  13 45; steps 31-44 stay GTO 00 (the book: "SST until display shows line 44"). All other steps equal the
  plain listing. Its script: g RAD, I = .0324 in R7, x1 = 1, eps = 1E-6, GSB 01 0.4472; 180 x pi / 25.6211;
  RCL 4 last f(x). PASS 3/3.
- Display note: the book prints the last f(x) as `1.3000-09`; the display shows the same digits with blank
  positions before the exponent, which the runner reads as `1.3000 -09`; that is what the script compares
  (the solution text on p31 says "Last f(x) = 1.30 x 10^-9").
- First run: GSB 01 => 0.4472 failed, still running after 30 s (the display showed the running state);
  the script now waits 120 s before the check.

## 11 Numerical Integration, Simpson's Rule
- Pages: description p32 (PDF 34); listing and instructions p33 (PDF 35); example p34 (PDF 36).
- Listing vs book: identical, steps 01-22.
- No user function: the program takes the values f(x_i) as data (from the table on p34), so no
  `-example` listing is needed; the script is on the plain listing.
- Example: integral of sin^2 x over 0..pi, h = pi/8: 0.0000, 0.0000, then 1.5708. PASS 3/3. 3 s waits after
  each R/S whose partial sum the book does not print.

## 12 Hyperbolic Functions
- Pages: description p35 (PDF 37); listing p36 (PDF 38); instructions p37 (PDF 39); examples p37-38
  (PDF 39-40).
- Listing vs book: identical, steps 01-23. Book step 24 GTO 00 not in ours (trailing GTO 00 only).
- Examples: sinh 2.5 6.0502; cosh 3.2 12.2866; tanh 1.9 0.9562; csch 4.6 0.0201; sech(-.25) 0.9695;
  coth(-2.01) -1.0366. PASS 6/6. 3 s wait between GSB and g 1/x.

## 13 Inverse Hyperbolic Functions
- Pages: description p38 (PDF 40); listing p39 (PDF 41); instructions and examples p40 (PDF 42).
- Listing vs book: identical, steps 01-30. Book step 31 GTO 00 not in ours (trailing GTO 00 only).
- Examples: 1.6094, 5.1929, -0.7753, 0.4812, 1.5668, 0.3031. PASS 6/6.

## 14 Circle Determined by Three Points
- Pages: description p41 (PDF 43); listing p42 (PDF 44); instructions p43 (PDF 45); examples p44-45
  (PDF 46-47).
- Listing vs book: identical, steps 01-47.
- Example 1 (FIX 2): 8.60, -11.25, 0.20, -143.00, y0 -2.08, x0 6.45, r 6.26. Example 2: 1.00, -1.00, 2.00,
  0.00, 0.00, 0.00, r 1.00. PASS 14/14. The book's "R/S STO n" lines are split with a 3 s wait.

## 15 Intersection of Line and Line
- Pages: description p45 (PDF 47); listing p46 (PDF 48); instructions and example p47 (PDF 49).
- Listing vs book: identical, steps 01-47.
- Example: c1 0.0000; xp 4.0000; yp 2.0000. PASS 3/3.

## Final run (temp copy of the whole folder)

| Program | Steps | Checks |
|---|---|---|
| 01 Quadratic Equation | 35 | PASS 6/6 |
| 02 Complex Arithmetic | 31 | PASS 6/6 |
| 03 Complex Functions | 39 | PASS 9/9 |
| 04 Determinant | 26 | PASS 5/5 |
| 05 Simultaneous Equations | 26 | PASS 2/2 |
| 06 Base b Base 10 | 27 | PASS 3/3 |
| 07 Base 10 Base b | 39 | PASS 2/2 |
| 08 Vector Cross Product | 23 | PASS 3/3 |
| 09 Angle Between | 19 | PASS 4/4 |
| 10 Newtons Method | 49 | no script (user function) |
| 10 Newtons Method-example | 49 | PASS 3/3 |
| 11 Numerical Integration | 22 | PASS 3/3 |
| 12 Hyperbolic Functions | 23 | PASS 6/6 |
| 13 Inverse Hyperbolic | 30 | PASS 6/6 |
| 14 Circle 3 Points | 47 | PASS 14/14 |
| 15 Intersection of Line | 47 | PASS 3/3 |

All 16 listings loaded and verified; 75 checks passed, none failed; the runner reported
`PASS: program loader`.
