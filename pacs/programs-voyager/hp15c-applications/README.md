# HP 15c Collector's Edition Advanced Functions Handbook: Applications

157: the programs in the "Application"/"Applications" sections. 17 listings; the sections with only
keystroke procedures or worked examples contribute none (noted below).

- Manual: `pacs/manuals-voyager/hp15c-ce-afh-en.pdf`
  (https://literature.hpcalc.org/official/hp15c-ce-afh-en.pdf), SHA-256
  `96df8b77bbabba32155dde224c4a5fc44eefd8e7967d391ce6edf880db874efc`. HP's own PDF (Edition 3, July 2023): the
  text layer is exact except that it drops the raised dots of `.n` operands — those never appear in these
  listings (the 15C prints the decimal-point key as code 48, and every step verified on the emulator). Book
  page n is PDF page n + 4. No part number is printed.
- Every step was read from the text layer by word positions (the codes column) and cross-checked against the
  keystroke glyph column; every listing loads and reads back through the emulated 15C.

| NN | Program | Book pages | Steps | Example | Status |
|----|---------|-----------|-------|---------|--------|
| 01 | Annuities and Compound Amounts | 26-38 | 108 | pages 33-38: every worked example (savings FV 259.74, i 0.53/6.39, mortgage -331.86, balloon 675.27, loan 592.44, balance 49,749.56 / 49,883.48, interest 6,975.31, lease 1,300.16 / 1,457.73) | ok (the earlier script cleared with f CLEAR Sigma instead of f CLEAR REG, leaving state behind; the listing was right) |
| 02 | Discounted Cash Flow Analysis | 39-44 | 68 | pages 43-44: NPV -4,108.06 and IRR 8.04; IRR 10.06 / 10.0649 | ok |
| 03 | Program for P(x), Q(x), erfc(x) and erf(x) | 60-64 | 83 | page 64: Q(20) = 2.754-89, P(1.234) = 8.914-01, erf(0.5) = 5.205-01 | ok |
| 04 | Storing and Recalling Complex Numbers Using a Matrix | 76-78 | 25 | pages 77-78: 2+3i and 7+4i stored and recalled, sum 9 / 7 | ok |
| 05 | Calculating the nth Roots of a Complex Number | 78-80 | 37 | page 80: z0 = 1.0000, z1 = 0.9980 | ok |
| 06 | Solving an Equation for Its Complex Roots | 80-85 | 59 | page 84: A 1.6279; B -0.1487, -0.1497, -0.1497 | ok (needs the 15C complex-RCL fix, core15c-s commit 1af49da1) |
| 07 | Contour Integrals | 85-89 | 57 | page 89: Re(I) -3.24-01, Re(Delta I) 7.87-04, 0.0008 | ok |
| 08 | Complex Potentials | 89-93 | 67 | page 94: streamline, final A 9 2, and all nine (x, y) pairs | ok |
| 09 | Constructing an Identity Matrix | 119-120 | 12 | page 119: no numeric example; the identity matrix it builds is checked | ok |
| 10 | One-Step Residual Correction | 119-121 | 14 | pages 120-121: inverse of a 3 x 3 matrix, uncorrected C and corrected B digit for digit | ok |
| 11 | Solving a System of Nonlinear Equations | 122-128 | 91 | page 127: first Newton iteration 1.1677, 1.0980, 3.5519, 2.1556 01 | ok |
| 12 | Least-Squares Using Normal Equations | 131-136 | 44 | pages 138-139: CPI regression, full and reduced models | ok |
| 13 | Least-Squares Using Successive Rows | 140-146 | 98 | pages 147-148: CPI fit row by row, then the 1968 row | ok |
| 14 | Eigenvalues of a Symmetric Real Matrix | 148-153 | 77 | page 154: ratios 0.8660 ... 5.8257-10 and the nine elements of A | ok |
| 15 | Eigenvectors of a Symmetric Real Matrix | 154-159 | 49 | page 158: the three eigenvectors | ok |
| 16 | Program to Store the Calculated Eigenvalues in Matrix E | 159 | 16 (printed 127-142) | - | listing only (renumbered 001-016; see the listing note) |
| 17 | Optimization | 160-171 | 149 | pages 169-171: the box of largest volume, 16.6661 | ok |

Sections with no numbered-step listing (contribute no program): Section 1's root-finding, polynomial and
extremum procedures; Section 2's integration examples; "Solving a Large System of Complex Equations"
(book pp. 128-130, a worked example); the text examples of Sections 3 and 4; the Appendix.

Printed errors in the book (each confirmed on the page image, settled by the KEYSTROKES column and keyed
steps, kept as comments in the listings):

- **03, step 001**: prints `42,32,11`; f LBL A is `42,21,11` (compare f LBL B at step 005), `42,32,11`
  cannot be keyed, and the example runs GSB A. Listed as 42,21,11.
- **12, step 010**: prints `45,16,22`; the keystrokes print RCL MATRIX B, and `45,16,12` keys and reads
  back as one step. Listed as 45,16,12.
- **14, step 031**: prints `43,43,11`; the keystrokes print RCL g A, and `45,43,11` keys and reads back
  as one step. Listed as 45,43,11.

Image check (vision-s): the three printed-error calls above are confirmed on the page images (03 step 001 prints
42,32,11 beside f LBL A; 12 step 010 prints 45,16,22 beside RCL MATRIX B; 14 step 031 prints 43,43,11 beside RCL g A).

- **01**: the listing (steps 001-108) agrees with the page image on every step. The earlier mismatch (592.39 /
  49,750.94 against 592.44 / 49,749.56) was the script clearing with f CLEAR Sigma (`f #32`) where the book says
  f CLEAR REG (`f #34`), which left the previous example's values in the registers. All worked examples now
  reproduce, including the SOLVE results (the IRR solves take a long emulated wait).
- **06**: all 59 steps agree with the page image. The emulator's B first diverged (0.1776, 0.3462, 0.3058) because a
  recall after ENTER kept the imaginary part of X in Complex mode (step 023); with the core fix (core15c-s, commit
  1af49da1) B gives the book's -0.1487, -0.1497, -0.1497. The script expects the book's values and needs that fix.
- Matrix programs: DIM is `f #23`, f MATRIX is `f #16`, RCL/STO MATRIX is `RCL #16` / `STO #16`, STO A / RCL A in User
  mode store and recall the next element, and the Index register is `STO #25`. Programs that work a long time
  need a long emulated wait before the next key (the harness's `wait:`).
- 05 has a script already; 03 keeps its own. 08's second example (Re(P(z)) with Re<>Im removed from subroutine B)
  and 11-13's later iterations that the book tabulates to three digits are not keyed.

Notes:

- 15C display formats in scripts: `f 7 n` is FIX n, `f 8 n` SCI n (gold legends on the 7 and 8 keys).
- `f #32` is f CLEAR Sigma, `f #45` is f USER, `g 4 0`/`g 5 0` are g SF 0 / g CF 0 (SF/CF are blue on 4/5).
- The book's keystroke font prints a label key followed by R/S as two glyphs; in scripts that is
  `E R/S` (the label stores its variable and stops, R/S runs the SOLVE driver).
