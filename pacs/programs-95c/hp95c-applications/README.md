# HP-95C Applications: transcriptions

225: Program Library entries from the book on the literature site at hpcalc.org
(00095-90003, 1977; the conventions are in ../README.md).

- Manual: `pacs/manuals-95c/hp95c-apps-en.pdf`
  (https://literature.hpcalc.org/community/hp95c-apps-en.pdf), SHA-256
  `0af18ff0f8a514932609506809aa10529b33d579faef71c4a774aa3babad553f`.
  A community scan; book page n is PDF page n + 2.

| NN | Program | Book pages | Steps | Example | Status |
|----|---------|-----------|-------|---------|--------|
| 01 | Factors | 21-22 | 32 | page 22: 924 = 2, 2, 3, 7, 11; 3623 is prime | ok (the prime takes a long label search; each GTO 7 wraps the program memory) |
| 02 | Greatest Common Divisor, Least Common Multiple | 23 | 33 | page 23: GCD(406, 266) = 14; LCM = 7714 | ok |
| 03 | Quadratic Equation | 6-7 | 42 | page 7: real roots −3.00 and 2.00; complex roots .75 ± 1.39i | ok |
| 04 | Primes | 20-21 | 33 | page 21: 101, 103, 107, 109, 113, then R/S halts the search | ok |
| 05 | Complex Operations | 8-12 | 123 | pages 11-12: chained complex division gives 2.50 + 9.00i, followed by the three cube roots of 8 | ok |
| 06 | Base Conversions | 17-20 | 65 | pages 19-20: all four examples, including decimal 0.2937 to octal 0.226277543 | ok |
| 07 | 3 x 3 Matrix Operations | 12-17 | 136 | pages 16-17: determinant −23.00, all nine inverse entries, solution (2, 3, 4) | ok (69 steps in A, 16 in B, 51 in C) |
| 08 | Annuities and Compound Amounts | 26-34 | 188 | pages 30-34: seven savings, loan, and lease examples, including remaining balance and accrued interest | ok (5 steps in A and 183 in B) |
| 09 | Solution to f(x) = 0 | 70-72 | 84 | pages 71-72: find the root 3.21 of ln(x) + 3x − 10.8074 and evaluate its residual | ok (slot B contains the editable example function) |
| 10 | Numerical Integration, Discrete Case | 72-74 | 43 | page 74: trapezoidal estimate 16.68 and Simpson estimate 16.58 | ok |
| 11 | Numerical Integration, Simpson's Rule | 75-77 | 61 | pages 76-77: area 8.36 using 16 subintervals | ok (slot B contains the editable example function) |
| 12 | Differential Equations | 77-79 | 76 | page 79: all three printed Runge-Kutta coordinate pairs | ok (slot B contains the editable example derivative) |
| 13 | Moon Rocket Lander | 36-38 | 62 | page 38: the whole printed descent (-50.0500, -55.0448, -55.0393, -30.0350, -35.0318, -40.0280, -45.0238, -50.0190), fuel 85.0000 then 75.0000, the crash at -25. | ok |
| 14 | Submarine Hunt | 39-47 | 154 | both printed game sequences with seeds 58 and 60, including both hits and final (8,4) | ok (A-005 is a faint 8) |
| 15 | Biorhythms | 48-51 | 94 | all nine printed physical, sensitivity and cognitive values for June 29–July 1 | ok |
| 16 | Count-Down Timer | 51-53 | 27 | all three alarm sequences and calibrated constant 15413.3336 | ok |
| 17 | Calendar Functions | 53-57 | 128 | 3022 days from April 12, 1961 to July 21, 1969; Wednesday and Monday; December 28, 1976 maturity date | ok |
| 18 | Rhumbline Sequence | 58-63 | 186 | Tokyo–San Francisco rhumbline sequence, 4470.7 nautical miles | ok |
| 19 | Great Circle Navigation | 63-65 | 64 | great-circle distance 4460.04 nautical miles and heading 54.37° | ok |
| 20 | Sight Reduction Table | 65-67 | 58 | altitude 42.4447 D.MS and azimuth 183.5° | ok |
| 21 | Time of Sunrise and Sunset | 67-69 | 105 | sunrise 15.28 and next-day sunset .50 GMT | ok |
| 22 | Curve Fitting | 80-85 | 105 | exponential, logarithmic and power fits, including inverse estimate 8.98 | ok |
| 23 | Covariance and Correlation Coefficient | 86-87 | 29 | sample covariance −191.00, population covariance −152.80, correlation −.90 | ok |
| 24 | Moments and Skewness | 88-89 | 45 | mean 4.00, second and third moments 1.72 and 1.43, skewness .63 | ok |
| 25 | Normal Distribution | 90-92 | 39 | densities .20 and .03, upper-tail probabilities .12 and .01 | ok |
| 26 | Inverse Normal Integral | 92-94 | 31 | probabilities .12 and .05 give 1.18 and 1.65 | ok |
| 27 | Permutation and Combination | 94-96 | 70 | P(43, 3) = 74046.00 and C(43, 3) = 12341.00 | ok |
| 28 | Random Number Generator | 96-97 | 9 | seed .5284163 produces the printed display sequence | ok |
| 29 | Chi-Square Evaluation | 98-100 | 37 | χ² = 4.84 (unequal) and 5.00 (equal) | ok |
| 30 | Paired t Statistic | 101-102 | 16 | t = −7.16 with 4.00 degrees of freedom | ok |
| 31 | t Statistic for Two Means | 103-105 | 44 | means 106.25 and 92.50, t = 1.73 | ok |
| 32 | Static Equilibrium of a Point | 106-109 | 53 | both reaction-force pairs (−664.38, 437.50), (90.98, 50.19) | ok |
| 33 | Composite Section Properties | 110-118 | 197 | all printed rectangle, beam and lumped-circle section values | ok |
| 34 | Cantilever Beams—Point Load | 119-123 | 60 | deflections at 12 in and all four outputs at 15 in | ok |
| 35 | Simply Supported Beams—Point Load | 123-126 | 55 | all four outputs at 38 in, including moment 4560 and shear 120 | ok |
| 36 | Fixed-Fixed Beam—Point Load | 126-130 | 84 | all eight outputs at 0 in and 40 in | ok |
| 37 | Field Angle Traverse | 132-134 | 67 | all four courses, area 26558.8204 and closure .2371 at 246.1844 D.MS | ok |
| 38 | Bearing Traverse | 135-138 | 72 | all four courses, area 8855.4922 and closure 1.0378 at 2.4219 D.MS | ok |
| 39 | Inverse | 138-140 | 54 | all printed distances and azimuths, area 26545.4956 and zero closure | ok |
| 40 | Sideshots | 141-143 | 65 | all printed values for two bearing shots and the inverse | ok |
| 41 | Coordinate Translation and Rotation | 144-146 | 39 | forward (1.23, −1.87) and reverse (−.17, 12.56) coordinates | ok |
| 42 | Triangle Solutions | 147-153 | 131 | all seven outputs in each SSS, SAS and SSA example | ok |
| 43 | Vector Operations | 153-156 | 75 | sum, polar conversion, dot product 3.00 and angle 82.23° | ok |
| 44 | Hyperbolics | 157-160 | 52 | all twelve direct and inverse hyperbolic results | ok |

The library covers all 44 programs in the book’s table of contents.

## What the book prints wrong

The listings are the book's, step for step (all 44 were read a second time against
the page images). Six programs have an error in their instructions or example; each
has a note in the Program Library that says so.

| NN | Book page | Printed | Should be |
|----|-----------|---------|-----------|
| 05 | 11 | 2 A ENTER 1 A, for −2 + i | 2 CHS ENTER 1 A |
| 16 | 53 | 15413.3336 as the display after B | printed on the paper; the display shows 0.0000 (B ends with GTO A) |
| 25 | 92 | .31938153 STO 0 | .31938153 STO 1 (the register table on page 91) |
| 32 | 109 | 0.06 after GSB 3 | 0.00 (a horizontal force; the results after it agree) |
| 33 | 114 | f REG to initialize | g REG (the three examples) |
| 44 | 160 | .65 C GSB 6, for −0.65 | .65 CHS GSB 6 |
