# HP-55 Mathematics Programs: transcriptions

226: Program Library entries from the book on the literature site at hpcalc.org
(00055-90003 Rev. C, 5/75; the conventions are in ../README.md).

- Manual: `pacs/manuals-hp55/hp55-math-en.pdf`
  (https://literature.hpcalc.org/community/hp55-math-en.pdf), SHA-256
  `2aca00a6c4f8ad97c154844a985ce1e94e5aa97c345a24a31b3ea1e2ac66d3c8`.
  A community scan; book page n is PDF page n + 4.

| NN | Program | Book pages | Steps | Example | Status |
|----|---------|-----------|-------|---------|--------|
| 01 | Complex Arithmetic, +, -, ×, ÷ | 6-8 | 48 | page 8: Examples 1-4 (10.40 -1.60i; -4.40 9.60i; 70.70 -14.20i; .25 .64i) | ok |
| 02 | Complex Functions ln z, log~w~ z, log~c~ z | 9-11 | 49 | page 11: ln(1+i) = .35 + .79i; log(1.49+4.13i) = 2.00 - 1.00i; log(-7.46+2.89i) = 3.00 + 4.00i | ok (the form prints "store z / enter w"; the program divides ln(keyed)/ln(stored), and its Example 2 fixes keyed = argument, stored = base) |
| 03 | Complex Functions \|z\|, z², √z, e^z, 1/z | 12-14 | 39 | pages 13-14: \|3+4i\| = 5.00; (7-2i)² = 45.00 - 28.00i; 1/(2+3i) = .15 - .23i; e^(3+4i) = -13.13 - 15.20i; √(7+6i) = 2.85 + 1.05i | ok |
| 04 | Complex Functions z^n, z^1/n | 14-15 | 43 | page 15: (3+4.5i)^5 = 926.44 - 4533.47i; (5+3i)^(1/3): the three roots 1.77 + .32i, -1.16 + 1.37i, -.61 - 1.69i | ok |
| 05 | Complex Functions z^w, z^1/w, c^z | 16-17 | 49 | page 17: (1+i)^(2-i) = 1.49 + 4.13i; back = 1.00 + 1.00i; 2^(3+4i) = -7.46 + 2.89i | ok |
| 06 | Complex Trigonometric sin z, csc z | 18-19 | 41 | page 19: sin(2+3i) = 9.15 - 4.17i; csc = .09 + .04i | ok |
| 07 | Complex Trigonometric cos z, sec z | 20-21 | 42 | page 21: cos(2+3i) = -4.19 - 9.11i; sec = -.04 + .09i | ok |
| 08 | Complex Trigonometric tan z, cot z | 22-23 | 47 | page 23: tan(4+.01i) = 1.16 + .02i; cot = .86 - .02i | ok (entry is b ENTER a, settled from the register column R1 = 2a and the emulator) |
| 09 | Complex Hyperbolic sinh z, csch z | 24-25 | 37 | page 25: sinh(3−2i) = −4.17 − 9.15i; csch(1+2i) = −.22 − .64i | ok |
| 10 | Complex Hyperbolic cosh z, sech z | 26-27 | 37 | page 27: cosh(1+2i) = −.64 + 1.07i; sech(1+2i) = −.41 − .69i | ok |
| 11 | Complex Hyperbolic tanh z, coth z | 28-29 | 47 | page 29: tanh(1+2i) = 1.17 − .24i; coth(1+2i) = .82 + .17i | ok |
| 12 | Complex Inverse Trigonometric asin z, acsc z | 30-31 | 48 | page 31: .56 + 2.94i and .06 − .09i | ok (step 47 uses code 12 for sin⁻¹, matching the printed key entry) |
| 13 | Complex Inverse Trigonometric acos z, asec z | 32-33 | 49 | page 33: 1.29 − 1.86i and 1.48 + .30i | ok |
| 14 | Complex Inverse Trigonometric atan z, acot z | 34-35 | 43 | page 35: 1.51 + .09i and .06 − .09i | ok |
| 15 | Complex Inverse Hyperbolic asinh z, acsch z | 36-37 | 48 | page 37: 3.07 + 1.27i and .03 − .09i | ok |
| 16 | Complex Inverse Hyperbolic acosh z, asech z | 38-39 | 49 | page 39: 2.94 + 1.01i and −.09 + 1.51i | ok |
| 17 | Complex Inverse Hyperbolic atanh z, acoth z | 40-41 | 45 | page 41: .09 − 1.51i and .14i | ok |
| 18 | Complex Polynomial Evaluation | 42-43 | 41 | page 43: −106.00 + 220.00i for the example polynomial at −7 + 5i | ok |
| 19 | Compounded Amount | 44-47 | 45 | pages 46–47: future and present value, number of periods, rate and compound interest | ok |
| 20 | Direct Reduction Loan — Interest Rate | 48-50 | 49 | page 50: .0050 per month from all three starting estimates | ok |
| 21 | Direct Reduction Loan — Payment, Present Value, Number of Time Periods | 51-53 | 49 | page 53: payment $150.32; present value $3991.55; n 48.29 (4.02 years) | ok |
| 22 | Direct Reduction Loan — Accumulated Interest, Remaining Balance | 54-56 | 49 | page 56: $7108.72 interest in payments 1-36; remaining balance $29,184.13 | ok (scan steps 09-11 and 17 unreadable; settled by both worked examples on the emulator — see the listing's LOOK note) |
| 23 | Direct Reduction Loan — Amortization Schedules | 57-59 | 31 | page 59: the three-row schedule (175.00/25.00/29975.00 ...), accumulated interest 524.56 | ok |
| 24 | Sinking Fund — Interest Rate | 60-62 | 49 | page 62: .1093 from three starting rates | ok |
| 25 | Sinking Fund — Payment, Future Value, Number of Time Periods | 63-65 | 49 | page 65: FV $7,159.29; payment $139.68; n 79.01 months (6.58 years) | ok |
| 26 | Discounted Cash Flow Analysis | 66-67 | 32 | page 67: C1 -69,090.91; C2 -46,363.64; C3 -1,510.14; C4 3,817.36 | ok (the scan's whole left column, steps 01-24, is illegible; 17-31 are forced by the right column and the formulas, 01-16 are a reconstruction — see the listing's LOOK note) |
| 27 | Depreciation Schedules — Straight Line | 68-69 | 22 | page 69: D $350.00, B_2 $1400.00 | ok |
| 28 | Depreciation Schedules — Sum-of-the-Year's Digits | 70-71 | 41 | page 71: D_2 $500.00, B_2 $1800.00 | ok |
| 29 | Depreciation Schedules — Variable Rate Declining Balance | 72-74 | 32 | page 74: D_4 $246.91, B_4 $493.83 (double declining) | ok (R is keyed as R/n per the register column) |
| 30 | Calendar Routines — Day of the Week, Days between Two Dates | 75-77 | 48 | page 77: Pearl Harbor N = 88305, W = 0 (Sunday); Feb 28 -> Mar 1, 1972 = 2 days | ok (the scan prints the conditional's display as "-1"; the emulator readback settles f GTO 11 — the 55's x<=y branch, per its Owner's Handbook) |
| 31 | Determinant and Inverse of a 2x2 Matrix | 78-79 | 45 | page 79: determinant -10.00, inverse -.20, .40, .30, -.10 | ok |
| 32 | Determinant of a 3 x 3 Matrix | 80-81 | 47 | page 81: Det = 54.00 for [-1 0 3; 7 1 -1; 2 3 0] | ok (left column illegible; settled by the formula and the legible right half — LOOK note; example matrix recovered from the 400-dpi scan) |
| 33 | 3x3 Matrix Inversion | 82-85 | 12 | page 84: all nine inverse entries of the determinant example, at FIX 2 | ok |
| 34 | Vector Cross Product | 86-87 | 36 | page 87: .40, -.42, .17 | ok |
| 35 | Simultaneous Equations in Two Unknowns | 88-90 | 41 | page 90: x = .14, y = -.24 | ok (steps 01-07 reconstructed from Cramer's rule and the legible remainder) |
| 36 | Simultaneous Equations in Three Unknowns | 91-93 | 47 | page 93: x = 3.00, y = 2.00, z = 1.00 | ok (the instructions reuse program 32) |
| 37 | 2x2 Matrix Multiplication | 94-95 | 48 | page 95: 5.00, 7.00, 5.00, 13.00 | ok |
| 38 | Angle Between, Norm, and Dot Product of Vectors | 96-99 | 28 | page 98: norms 9.35 and .48, dot product 4.40, angle 8.11° | ok |
| 39 | Sine Integral | 100-101 | 38 | page 101: Si(.69) = .67 and Si(9.8) = 1.67 | ok |
| 40 | Cosine Integral | 102-103 | 44 | page 103: Ci(1.38) = .46 and Ci(5) = -.19 | ok |
| 41 | Exponential Integral | 104-105 | 45 | page 105: Ei(1.59) = 3.57 and Ei(.61) = .80 | ok |
| 42 | Numerical Integration — Trapezoidal Rule | 106-107 | 33 | page 107: .25 step gives 4.0625 | ok |
| 43 | Numerical Integration — Simpson’s Rule | 108-109 | 42 | page 109: .25 step gives 4.0000 | ok |
| 44 | Numerical Solution to Differential Equations | 110-111 | 29 | page 111: all five Euler steps | ok (includes the printed derivative example) |
| 45 | Linear Interpolation | 112-113 | 25 | page 113: .28113 and .27540 | ok |
| 46 | Quadratic Equations | 114-115 | 49 | page 115: both sets of real roots and the complex pair | ok |
| 47 | Synthetic Division | 116-117 | 46 | page 117: coefficients 1, -2, 3, -4, -8 and remainder -8 | ok |
| 48 | Factoring Integers and Determining Primes | 118-119 | — | 823 is prime, 221 = 13 × 17 | manual procedure |
| 49 | Polynomial Evaluation | 120-121 | 19 | page 121: f(2) = 11.00 | ok |
| 50 | Number in Base b to a Number in Base 10 | 122-123 | 49 | page 123: 5.31 and 161.00 | ok |
| 51 | Number in Base 10 to a Number in Base b | 124-125 | 37 | page 125: 101.00 (packed base 17) and 10.01010101 | ok |
| 52 | Newton’s Method Solution to f(x) = 0 | 126-129 | 37 | page 128: the cubic converges to 2.00 | ok (includes the printed cubic example) |
| 53 | Trigonometric Functions (cot, sec, csc and inverses) | 130-131 | — | 1.73, 1.41, 1.00, 11.31°, 60.00°, 14.48° | manual procedure |
| 54 | Versine, Coversine, Haversine, Exsecant | 132-133 | 26 | 1.1736, .0152, .5868, -6.7588 | ok |
| 55 | Hyperbolic Functions | 134-135 | 28 | all six printed hyperbolic examples | ok |
| 56 | Inverse Hyperbolic Functions | 136-137 | 36 | all six printed inverse hyperbolic examples | ok |
| 57 | Polygons Inscribed in a Circle | 138-139 | 35 | radius-5 hexagon: side 5.00, area 64.95 | ok |
| 58 | Polygons Circumscribed about a Circle | 140-141 | 27 | side 5.77 and area 86.60 | ok |
| 59 | Circle Determined by Three Points | 142-143 | 49 | centers and radii (6.45, -2.08), 6.26 and (0, 0), 1.00 | ok |
| 60 | Equally Spaced Points on a Circle | 144-146 | 39 | eight coordinate pairs in radians and degrees | ok |
| 61 | Triangle Solution — B, b, c | 147-149 | 46 | 65.73, 80.60, 56.06, 114.27, 32.06, 30.16 | ok |
| 62 | Triangle Solution — a, b, c | 150-151 | 47 | 123.99, 32.35, 23.66 | ok |
| 63 | Triangle Solution — a, A, C | 152-153 | 34 | 76.57, 25.83, 23.49 | ok |
| 64 | Triangle Solution — a, b, C | 154-155 | 24 | 125.35, 30.34, 120.99 | ok |
| 65 | Triangle Solution — a, B, C | 156-157 | 37 | 76.17, 15.01, 24.15 | ok |
| 66 | Area of a Triangle — a, b, c | 158-159 | 30 | 18.82 | ok |
| 67 | Area of a Triangle from Vertex Coordinates | 164-165 | 29 | area 6.00 | ok |
| 68 | Area of a Polygon | 166-167 | 39 | area 19.50 | ok |
| 69 | Spherical Triangle Solution A, b, c | 168-169 | 28 | side a = 22.71 | ok |
| 70 | Spherical Triangle Solution a, b, c | 170-171 | 42 | angles .52°, 21.63°, 158.05° | ok |
| 71 | Spherical Triangle Solution A, B, C | 172-173 | 42 | sides 1.10°, 51.51°, 52.53° | ok |
| 72 | Translation and/or Rotation of Coordinate Axis | 174-175 | 30 | (0, -1) and (1.23, -1.87) | ok |

The library provides 70 loadable programs. The remaining two entries are manual
procedures from the book:

- Entry 48 uses trial division. Test prime divisors up to the square root of the
  remaining integer, divide out each factor, and repeat. The book supplies a
  prime table and keystroke worksheet.
- Entry 53 takes reciprocals of tangent, cosine, and sine for cotangent, secant,
  and cosecant. For the inverse examples, take the reciprocal first and then use
  the matching inverse trig key. Use the angle mode specified in each example.
