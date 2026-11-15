# HP-19C/HP-29C Applications Book, programs 19-35: listing and example check

Listings: `pacs/programs-teenix/hp19c29c-applications/29c/<name>.txt` (unchanged).
Scripts: `/tmp/np-teenix-15b/scripts/29c/<name>.script`.
Book: `/tmp/np-teenix-15b/manuals/hp19c29c-apps-en.pdf`. PDF page = book page + 2.

## How the listings were compared

This book does not print STEP / KEY ENTRY / KEY CODE columns. Every program listing is
an HP-19C printer tape: step number and printed mnemonic only (e.g. `13 ST+9`, `21 RC.1`,
`32 X<0?`), so there are no printed key codes to compare digit for digit. I decoded each of
our key codes to the 19C mnemonic through the HP-29C keyboard (row/column codes; f = 14,
g = 15; shifted digit keys keep their physical code, e.g. f SIN = 14 52, g e^x = 15 42,
g pi = 15 73; STO+ n = 23 51 0n; RCL .n = 24 .n; LBL n = 15 13 0n; STO i = 23 22;
GTO i = 13 22). Then I compared that with the tape at 300 dpi, step by step. The tape font
makes 0 (slashed) and 8, and 3 and 9, hard to tell apart. Where they were unclear I zoomed
to 600 dpi, checked the register map and the code's logic, and ran the examples.
Because every listing page is a 19C tape, all the listings show 19C printed output. No
other 19C printouts are shown in the example sections.

All 17 listings load and pass the loader's read-back check ("Loaded and verified").

## Per program

| # | Program | Listing (PDF p.) | Examples (PDF p.) | Listing vs book | Script result |
|---|---|---|---|---|---|
| 19 | Numerical Integration | 88 | 89-90 | identical (83 steps) | PASS 3/3 (Ex. 1) |
| 20 | Ideal Gas | 92 | 93-94 | identical (43) | PASS 5/5 |
| 21 | Isotope Decay | 97 | 98-99 | **differs at step 02** | PASS 2/2 (the example does not use the faulty path) |
| 22 | Acid Base | 101 | 102-103 | identical (84) | PASS 7/7 |
| 23 | Curve Fitting | 106 | 107-108 | **differs at step 21** | **FAIL 2/20** |
| 24 | Normal Distribution | 111 | 112-113 | identical (96) | PASS 6/6 |
| 25 | Fact Perm Comb | 115 | 116-117 | identical (84) | PASS 6/6 |
| 26 | Static Equilibrium | 119 | 120-122 | identical (53) | PASS 8/8 |
| 27 | Section Properties | 125 | 126-128 | identical (98) | PASS 24/24 |
| 28 | Field Angle | 130 | 131-134 | identical (92) | PASS 33/33 |
| 29 | Horizontal Curve | 137 | 138-139 | identical (93; book also prints step 94 R/S = cleared memory) | PASS 27/27 |
| 30 | Coord Translation | 141 | 142-144 | identical (37) | PASS 9/9 |
| 31 | Triangle Solutions | 147 | 148-153 | identical (95) | PASS 50/50 |
| 32 | Circle Determined | 155 | 154, 156 | identical (98) | PASS 3/3 |
| 33 | Intersections 1 | 160 | 163-165 | identical (97) | PASS 4/4 |
| 34 | Intersections 2 | 161 | 164-165 | identical (93) | PASS 6/6 |
| 35 | Intersections 3 | 162 | 164, 166 | identical (67) | PASS 6/6 |

### 21 Isotope Decay: step 02 differs
- Book (PDF p. 97): `02 STO0`. Our listing: `02  23 08` (STO 8). The book needs STO 0 here.
  Its register map gives R0 = i, and the routine is `LBL 0, STO 0, RCL i, STO 2, RTN`: it
  stores the isotope number in the index register and then recalls that half-life
  (instructions step 2, `index GSB 0`). The 0 glyph is the same as in `01 *LBL0`.
- The book's only example enters the half-life with `STO 2` (instructions step 2') and never
  runs `GSB 0`, so the official script passes 2/2.
- Diagnostic in scratch, not an official script (667.20 STO 6, 6 GSB 0, RCL 2, then the example):
  - Our listing: `GSB 0` shows 0.00, R2 = 0.00, and the example then shows `Error`.
  - The same listing with step 02 = 23 00: 667.20, 667.20, 167.97, all pass.
- Teenix transcription error (STO 8 instead of STO 0). The listing was not changed.

### 23 Curve Fitting: step 21 differs
- Book (PDF p. 106, checked at 600 dpi): `21 GSB9`. Our listing: `21  12 03` (GSB 3). LBL 9
  (steps 49-56) is the 2x2 determinant subroutine that steps 27 and 38 also call. Step 21
  needs it to form det = n*Sum(x^2) - (Sum x)^2 from RC.0, RC.2, RC.1, RC.1. Our GSB 3 runs the
  r^2 routine instead.
- Official script, 4 examples (linear, exponential, logarithmic, power): 2 of 20 checks pass.
  Data entry passes (5.00, 6.00). The first result fails: `GSB 2 => 33.53` shows -736.52,
  then R/S shows `Error`, GSB 3 shows `3.`, and GSB 4 shows 0.00. All 4 examples fail the same way.
- Diagnostic: the same script with step 21 = 12 09 in a scratch copy passes 20/20.
- Teenix transcription error (GSB 3 instead of GSB 9). The listing was not changed.

## Script notes (honest list of every liberty)
- **FIX settings:** these programs never set FIX, so I added `f FIX 2` (`f #11 2`) at the start
  to show the book's 2-decimal values: 19, 20, 23, 24, 25, 26, 27, 30, 31, 32, 33, 34, 35.
  - 20 Example 2 uses the book's own `g 1/x f FIX 3`.
  - 21 and 22 set FIX 2 / SCI 2 themselves. 28 and 29 set FIX 4 themselves.
- **29 Horizontal Curve:**
  - The book prints the PC echo as 785.40 and the second "L" as 284.000, while the program
    shows FIX 4. For those two checks only I pressed `f FIX 2` and `f FIX 3`, then restored FIX 4.
  - The book prints `.5445` and `.2325`. The display shows `0.5445` and `0.2325` (same value;
    the book drops the leading zero).
- **22 Acid Base:** the book prints SCI results as `3.41 -05`. The display text has 5 spaces
  (`3.41     -05`). Only the spacing of the expected text was matched; the digits are the book's.
- **33 Intersections 1:** the book prints `9.9999999+99 (Neglect)` for `GSB 1` on the vertical
  line. Not checked: the book itself says to ignore it, and the display shows `9.9999999 99`.
- **19 Numerical Integration, Example 2** (explicit f(x), 8.36) needs f(x) keyed into program
  memory in PRGM mode, which scripts cannot do, so it is not in the official script. A
  diagnostic copy of the listing with the book's f(x) steps added after LBL 0 gives 8.36 (PASS).
- **31 Triangle Solutions, Example 3:** the final `R/S` ("No Operation") has no printed display
  and is not checked.
- **Waits:** some routines (31's SSA case, 20's GSB 2) run longer than 1-5 s. A key pressed
  while a program runs is lost, so unchecked computing lines are followed by `wait: 3` or
  `wait: 15`.
- Examples 2-4 of 23 print only data and solutions. I keyed them per the user instructions
  (`f CLEAR REG`, code `STO 0`, `x ENTER y GSB 1`, then `GSB 2`, `R/S`, `GSB 3`, `x GSB 4`).

## Other observations (book = our listing, not differences)
- 33 step 58 and 32 step 80 use `GTO 0`, but neither program has a LBL 0. Both the book and
  our listing have it, so it is not a transcription difference.
  - In 33 it reaches Error for parallel lines.
  - In 32 the x1 = x2 branch (`LBL 9: RCL 5, x<>y, GTO 0`) always ends in Error, even though
    the book's remark says the points are rotated (that rotation is LBL 8, used for x1 = x3).
- Paths no example reaches were checked only on the tape:
  - 21 LBL 7 (solve for t)
  - 22 GSB 2, 3, 5
  - 32 LBL 8 and LBL 9
  - 33 LBL 2, 3, 7
  - 34 LBL 3/4 at steps 73-93
