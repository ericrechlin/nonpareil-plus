# HP-41 Advantage Pac (Advanced Solutions Pac): the manual's examples

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-advantage-en.pdf`
- SHA-256: `f0c7a630e413c0f79c5ad815719a3a49223437d53c5255815551a2b1fee741e5`
- Title as printed: "The HP-41 Advantage, Advanced Solutions Pac"
- Part number as printed: 00041-90546 (reorder number; "Printed in U.S.A. 8/85")
- Date as printed: July 1985
- Module: `ADVANTAGE.MOD`, model 41cv (the manual names no other). Page numbers below are the
  manual's printed pages (PDF page = printed page + 2).

Run: `build/native-small/np-program-loader-test build/all-calculators --listings pacs/pacs-hp41-applications/advantage`

| NN | Program (contents entry) | Pages | Examples | Script | Status |
|----|--------------------------|-------|----------|--------|--------|
| 01 | The Matrix Program (MATRX) | 19-29 | 2 (real 2x2: inverse, transpose, determinant, solution; complex 2x2 inverse with a corrected entry) | `01 Matrix Program.script` | 43 of 43 checks pass |
| 02 | Matrix Functions | 30-60 | 3 (determinant of inverse of transpose; complex circuit with MSYS; cabbage and broccoli with MSYS) | `02 Matrix Functions.script` | 22 of 22 checks pass |
| 03 | Finding the Roots of an Equation (SOLVE) | 61-70 | 2 (x^2-3x-10=0 with both roots; ridget flight time) | `03 Finding the Roots of an Equation.script` | 30 of 30 checks pass |
| 04 | Polynomial Solutions and Evaluations (PLY) | 71-78 | 3 (quintic; quartic with complex roots; evaluation at 2.5 and -5) | `04 Polynomial Solutions and Evaluations.script` | 39 of 39 checks pass |
| 05 | Numerical Integration (INTEG) | 79-86 | 2 (J0(1); FIX/SCI accuracy and uncertainty) | `05 Numerical Integration.script` | 16 of 16 checks pass |
| 06 | Differential Equations (DIFEQ) | 87-92 | 2 (first order, label FX; second order, label DIF) | `06 Differential Equations.script` | 58 of 58 checks pass |
| 07 | Operations with Complex Numbers | 93-100 | 4 (z1/(z2+z3); cube roots of 8; e^(z^-2); sin(2+3i)) | `07 Operations with Complex Numbers.script` | 29 of 29 checks pass |
| 08 | Vector Operations (VC) | 101-116 | 2 (triangle area with the Vector Calculator; three loads along a 175 degree line) | `08 Vector Operations.script` | 39 of 39 checks pass |
| 09 | Coordinate Transformations (TR) | 117-126 | 2 (2-D with four points; 3-D translation and rotation, both directions) | `09 Coordinate Transformations.script` | 42 of 42 checks pass |
| 10 | Number Conversions and Boolean Logic | 127-132 | 2 (65 in binary/octal/hex; rotate, add, AND) | `10 Number Conversions and Boolean Logic.script` | 15 of 15 checks pass |
| 11 | Curve Fitting (CFIT) | 133-142 | 2 (straight line with a corrected pair; best fit) | `11 Curve Fitting.script` | 51 of 51 checks pass |
| 12 | The Time Value of Money (TVM) | 143-151 | 2 (mortgage in two parts, End mode; quarterly savings, Begin mode) | `12 The Time Value of Money.script` | 21 of 21 checks pass |

The Program Index (inside back cover) lists the same programs. No worked example is skipped.

## Notes on the scripts

The manual's text layer is poor; every example was read from the rendered page images.

- Function names with digits or signs (`J01`, `R17`, `R,R17`, `C+`, `Z^1/N`, `VXY`, `V+` ...) are
  keyed on the Alpha keyboard with `keys:` lines. In ALPHA mode on the emulated 41 a letter is the
  key's blue letter (R is the 7 key, Z the 1 key, N the ENTER key ...), a digit is `shift` and its key, the
  comma is the `.` key and the up-arrow is `shift ENTER`. The loader's `alpha:` line would key a digit
  as the letter on its key. Each such script says which keys it uses.
- The first character typed after ALPHA is turned on replaces the old Alpha register, so `R17` can be
  keyed after `R` without CLA.
- After `HEXIN` the program takes letters from the keys' Alpha letters (F is x<>y, A is Sigma+) and digits
  from the number keys.
- Menu glyphs the display cannot show appear as `?` (the up-arrow of "tN tO NEW", the triangle of
  "ROT(angle)?", the angle sign in the Vector Calculator menu, the sigma of "Sigma+ CLSigma FIT",
  the superscript T of LBL^T). Checks use the displayed `?`.
- The manual's prompts that show an element's old value as a symbol or blank (`1:1=a11?`, `1:1=    ?`) carry
  no check; dimensions and results are checked.

### Where a check differs from the printed manual

- 02 Matrix Functions, example 2: the manual stops after the viewed results `IM.2:1=0.1543`; one more
  `R/S` ends the editor so that the next example's keys are accepted.
- 03 SOLVE: the manual shows `TEST_` (ALPHA mode on) after the name is keyed; the script has ALPHA off,
  so that line has no check. Display shows `01 LBL?TEST` for the manual's `01 LBLTTEST`, and `E?X` for `E^X`.
- 04 PLY, example 3: the manual prints `5 CHS R/S` for the second value. R/S only returns to the menu (the
  instruction table, step 5), so the script uses `R/S` then `5 CHS A` (FX), as for 2.5. The printed result
  `F<X>=-29.0000` is checked as printed.
- 10 Number Conversions: the manual prints `FA407_ H`; with FIX 4 the display groups four digits
  with a comma, `F,A407_ H`, as the manual's own `100,0001 B` shows, so the check uses the comma.
- 11 Curve Fitting: the manual prints `b= 1.7601` and `a= 1.8515` with a space before a positive number
  (typeset alignment; `a=33.5271` has none); the display shows `b=1.7601`, `a=1.8515`.
- 12 TVM: the manual prints `PV=53955.92`, `PV=53500.00`, `FV=4000.00`; the display (FIX 2) separates
  thousands, `PV=53,955.92` and so on.
- 05 INTEG: the four-place integral takes longer than a check waits, so the script waits first.
