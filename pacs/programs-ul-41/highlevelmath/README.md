# HP-41 Users' Library Solutions: High-Level Math

- Manual: `pacs/manuals-ul-41/hp41-ul-highlevelmath-en.pdf`
- SHA-256: `05bc9d2089f5708d024f99511b51868492e622d25e126298035fdb75c480443f`
- Title: HP-41 Users' Library Solutions: High-Level Math (nine programs: integrals, eigenvalues, polynomials,
  quadrature, gamma, Bessel/error function, 4x4 matrix). Part number and date as printed: see the back cover
  of the scan (not transcribed here).
- Book page n is PDF page n + 4.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Sine, Cosine, Exponential Integrals | 1-6 | 78 | 004 | script (six examples) | ok |
| 02 | Eigenvalues and Vectors of 3rd-Order Systems | 7-17 | 281 | 028 | script (41CX) | ok |
| 03 | Eigenvalues for 3rd-Order Systems | 18-26 | 279 | 022 (example) / 028 (instructions) | script (41CX) | ok |
| 04 | Chebyshev, Legendre, Hermite, Laguerre Polynomials | 27-34 | 202 | 007 | script (four examples) | ok |
| 05 | Sixteen-Point Gaussian Quadrature | 35-41 | 102 | 021 | script (both examples) | ok |
| 06 | Gamma Function | 42-47 | 60 | 001 | script | ok |
| 07 | Bessel Functions, Error Function | 48-57 | 228 | 007 | script (41CX) | ok |
| 08 | Characteristic Equation of a 4x4 Matrix | 58-66 | 271 | 026 | script (41CX) | known difference (below) |
| 09 | 4x4 Matrix Operations | 67-78 | 428 | 029 | script (41CX; examples 1 and 2) | ok |

Every program has a worked example, so none is formula-settled. 02, 03, 07, 08 and 09 are longer than the
41CV import takes, so their scripts use `model: 41cx`.

## Known differences

- 08 Characteristic Equation of a 4x4 Matrix (page 59): the book shows `R1=-1.000`, `R2=0.000`, `R3=7.000`,
  `R4=2.000` (three decimals). The listing as printed sets `FIX 4` (step 32) and nothing in the output
  routine changes it, so the calculator shows `R1=-1.0000` ... The values agree; the script expects four decimals.

## Printed forms and notes

- 01 steps 73 and 75, 04 steps 194 and 198: the tape prints `"⊢I<"`, `"⊢>="` (and `"⊢<"`, `"⊢>="`): the printer
  draws the `(` and `)` characters as `<` and `>`. The book's own displays show `SI(0.69)=0.67`,
  `T3(0.40)=-0.94`, and the calculator shows parentheses for `(` `)`, so the listing writes `(` and `)`.
  (The geometry book's `"WHERE<L,R,A,B>?"` is probably the same printer glyph, and is kept there as printed.)
- Displays longer than 12 cells show their last 12 (a comma or point takes no cell): the script checks
  04 `H5(3.00)=3,816.00` as `(3.00)=3,816.00`, 02 `V2,2=-1.0000E-9` as `2,2=-1.0000E-9`, 07 `ERFC=1.237405E-10`
  as `=1.237405E-10`.
- 02, 03: after `READY`, the first R/S runs the calculation; the script waits (`wait: 20`) before reading the first result.
- 05: the book keys f(x) = 1/X^2 under label X after the program (`GTO ..`, PRGM, LBL X, 1/x, x^2); the script keys it
  the same way. At the `NAME?` prompt ALPHA is already on (AON), so the name is typed with `keys: X`, not `alpha: X`.
- 09 has `LBL 03` three or four times (steps 126, 162, 200, 300, 323, 343), as printed; GTO 03 finds the next one below.
  Steps 394 and 395 are both `SF 05`, as printed.
- 01, 03, 05 and 09 end with `END`; 02, 04, 06, 07, 08 end with `.END.`, as printed (the compiler accepts both).
