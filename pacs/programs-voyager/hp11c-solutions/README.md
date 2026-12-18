# HP-11C Solutions Handbook (00011-90009, April 1981)

157. Status: **complete**: every program of the book's contents ships (the book has 38 contents items; First- and Second-Order Differential Equations is two programs).

- Manual: `pacs/manuals-voyager/hp11c-sh-en.pdf` (https://literature.hpcalc.org/community/hp11c-sh-en.pdf), community colour scan, SHA-256
  `5d875a5cc97e436b30da804822d3304aa874d931a4859964560fcd882c15d4f0`. Book page n is PDF page n + 2. The text layer is OCR with
  errors; every listing page is read against its image (`tools/voyager_books.py page`). The program on book page 5 ("A Word About Program
  Usage", Ohm's Law, "not a complete listing") is a format illustration, not a program of the book.
- Scripts: `f USER` is f on the RCL key (`f #45`); `g DEG` is `g 7`; `f FIX 4` is `f 7 4`.

| NN | Program | Book pages | Steps | Example | Status |
|----|---------|-----------|-------|---------|--------|
| 01 | Coordinate Transformations | 8-12 | 44 | pp.11-12, 7 values | ok. The text layer read step 003 as `335703`; the page shows `33` |
| 02 | Complex Operations | 12-21 | 186 | pp.18-21, examples 1 to 4 (z1/(z2+z3), the cube roots of 8, e^(z^-2), sin(2+3i)) | ok. Read straight from the page images (no OCR); the book prints `2.500` for `2.5000` |
| 03a | First- and Second-Order Differential Equations: first-order program | 21-26 | 62 | p.27, example 1 (the function is keyed after step 060 as the book shows) | ok |
| 03b | First- and Second-Order Differential Equations: second-order program | 21-26 | 95 | p.28, example 2 (the function is keyed after step 087) | ok |
| 04 | 16-Point Gaussian Quadrature | 30-34 | 40 | p.33, example 1 (sin x from 0 to pi = 2.0000) and p.34, example 2 (5x^2 + 3 from 0 to 4 = 118.6667) | ok (steps 010 and 016 were transcribed wrong at first: the Error 4 was a missing label). The book prints w8 = 1.894506150-01; the exact 16-point weight is 0.1894506105, keyed as printed |
| 05 | Base Conversions | 34-39 | 120 | p.38, example 1 (octal addresses to decimal) and example 2 (octal to hexadecimal: 1.130000 16 and 1.302141 25) | ok. Re-read independently from the page images: all 120 steps agree. The earlier `2.090707 14` was a script error (a bare `f` pressed to show the display left the f prefix active, which swallowed the leading 1 of the next number) |
| 06 | Circle Determined by Three Points | 39-42 | 83 | p.42, the circle through (1,1), (3.5,-7.6), (12,0.8) | ok |
| 07 | Vector Operations | 42-48 | 88 | p.46, example 1 (addition, dot product, cross product, angle); examples 2 and later not keyed | ok |
| 08 | Normal Distribution | 48-51 | 54 | p.51, f(x) and Q(x) at 1.18 and -2.28 (and the 6 constants) | ok; **known difference**: the book prints `2.31 -01` for 0.2316419 in SCI 2, the calculator shows `2.32 -01` (a misprint) |
| 09 | Inverse Normal Distribution | 51-54 | 53 | p.54, Q = 0.12 and 0.95 | ok |
| 10 | Chi-Square Distribution | 54-57 | 55 | p.57, examples 1 and 2 | ok |
| 11 | t Distribution | 58-61 | 82 | p.61, I(2.201, 11) and I(2.75, 30) | ok |
| 12 | F Distribution | 61-65 | 83 | p.65, examples 1 and 2 | ok |
| 13 | Moments, Skewness and Kurtosis | 66-70 | 101 | p.70, examples 1 (ungrouped) and 2 (grouped) | ok; the book prints the counter `1.000` ... in a 4-digit display, the calculator shows `1.0000` |
| 14 | Analysis of Variance (One Way) | 71-74 | 53 | p.74, three treatments | ok |
| 15 | Spearman's Rank Correlation Coefficient | 74-78 | 30 | p.78, 15 students incl. the book's erroneous entry and its correction | ok |
| 16 | Contingency Tables | 78-85 | 99 | pp.83-85, examples 1 (2 x 3) and 2 (3 x 4, incl. the book's erroneous entry and its correction) | ok |
| 17 | Reactance Chart | 86-88 | 54 | p.88, examples 1 and 2 | ok. Printed error: step 030 prints `44,21,0` for `f LBL 0` (on the page, not an OCR error); listed as `42,21,0` |
| 18 | Ohm's Law | 89-92 | 79 | pp.91-92, examples 1 and 2 (V,I -> R,P; V,R -> I,P) | ok |
| 19 | Impedance of a Ladder Network | 92-96 | 64 | p.95, one 5-element ladder (impedance magnitude and angle at each step) | ok. Printed error: step 013 prints `43,21,13` for `f LBL C` (listed as `42,21,13`) |
| 20 | Smith Chart Conversions | 96-101 | 73 | p.100, examples 1 to 4 | ok |
| 21 | Ideal Gas Equation of State | 101-104 | 62 | p.104, examples 1 and 2 | ok |
| 22 | Conduit Flow | 104-110 | 119 | p.111, heat-exchanger example (pressure drop, Re, f) | ok; step 073 corrected to `15` (1/x) after an independent re-read (it had been keyed as `16`) |
| 23 | Simply Supported Beams | 111-120 | 150 | pp.119-121, examples 1 to 3 (deflection, slope, moment, shear; superposition) | ok. Printed error: step 137 prints `43,21,0` for `f LBL 0`; listed as `42,21,0` (the label is never used: GTO 0 goes to the first LBL 0, step 110) |
| 24 | Equations of Motion | 121-126 | 175 | p.127, examples 1 and 2 | ok |
| 25 | Soderberg's Equation for Fatigue | 127-131 | 90 | p.132, maximum load example | ok |
| 26 | Composite Section Properties | 132-141 | 145 | pp.139-141, examples 1 (3 x 5 rectangle) and 2 (three-section beam) | ok |
| 27 | pH of Weak Acid/Base Solutions | 142-147 | 97 | p.146, examples 1 and 2; the instruction table's step 6 (label E: pOH, [OH-], Kb) checked against its formulas | ok |
| 28 | Beer's Law | 147-151 | 59 | p.151, the phosphorus example, also keyed through labels E, B and C (same result) | ok; the book prints `31.000`, the calculator shows `31.0000` |
| 29 | Mortgage Loan Interest Rate | 152-155 | 56 | p.154, the $2500 car loan | ok |
| 30 | Discounted Cash Flow Analysis | 155-159 | 52 | pp.157-159, examples 1 (the $70,000 property) and 2 (purchase vs lease) | ok |
| 31 | Amortization Schedules | 159-166 | 108 | pp.164-165, examples 1 and 2 | ok |
| 32 | Depreciation | 166-174 | 150 | pp.172-173, the $375,000 example (straight line, declining balance, sum of the years' digits) | ok. The OCR layer was wrong in about 20 steps of this listing; read again from the page images |
| 33 | Moving Average | 173-176 | 45 | p.176, example 1 | ok. The OCR layer lost the dot of two operands (`44 .8`, `45 .8`) |
| 34 | Break-Even Analysis | 176-181 | 52 | p.180, the magazine example | ok |
| 35 | Moon Rocket Lander | 181-185 | 91 | none: a game, the book has no worked example | listing read back; independently re-read from the page images, all 91 steps agree |
| 36 | Arithmetic Teacher | 185-188 | 48 | pp.187-188, the first moves of the MAX = 10, s = 0.2 example; the division path (D) on the same problems | ok |
| 37 | Nim | 188-191 | 62 | none: the book has no worked example; the script checks the instruction table (A shows MAX, B shows -N) and the signs of the first moves (positive after yours, negative after the HP-11C's) | ok |
| 38 | Field Angle Traverse | 192-196 | 57 | p.196, the four-sided traverse | ok |

Numbering follows the book's contents (Coordinate Transformations 01, Complex Operations 02, Differential Equations 03a/03b, 16-Point Gaussian
Quadrature 04, Base Conversions 05, Circle Determined by Three Points 06, Vector Operations 07, Normal Distribution 08 ...). The OCR text layer
was wrong in 1 to 4 steps of nearly every listing (a stray digit, `0f1`, `43111`, a dropped step, `44.40,6` for `44,40,6`); each was settled
from the page image, and every example result agrees with the book, so no remaining error changes a printed result.

**Steps no worked example exercises** (read from the page image only): the other input combinations of Ohm's Law (only V,I and V,R are
examples), Reactance Chart (examples give f, X, L and C for two cases), Ideal Gas (T, n and V as unknowns), Conduit Flow (the velocity
branch, label B, and the laminar branch), Simply Supported Beams (the distributed-load-only paths beyond the examples), Soderberg
(the minimum-load and area branches C and D), Composite Section (the approximate-area input C, example 2), Contingency Tables (3 x k).
