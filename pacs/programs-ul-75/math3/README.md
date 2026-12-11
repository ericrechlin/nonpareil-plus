# Math III (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-math3-en.pdf
  (item https://literature.hpcalc.org/items/1085), 92 PDF pages, 26,563,680 bytes,
  SHA-256 `3c43cf13f3429ed1aac3bf2f154a91474774175ce4b3f588fc62f774cda4b5e1`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Math III".
- Back cover: "00075-90063 Printed in U.S.A.", reorder no. 00075-13005; undated. The
  listings read "Revision 11/01/1982" (Gamma Function: "Revision 11/01/82").
- Book page N is PDF page N + 6. Table of contents on PDF pages 5-6.
- Author of every program, as the table of contents prints it: Frank Flaherty.
- The book never names the HP-75 files: there is no file name in the listings, the instructions
  or the back cover. The names here (FFT, FFSTIN, AFFS, SPHARM, ELINT, BESAE, BESBR, GAMMA, ERF,
  LEGEND) come from a list of the distributed disc's files (00075-12014), taken in the order of the
  contents.

The listings are printed by an HP-75 printer, 35 characters a line; each was
read from the scan by eye and its spacing counted cell by cell on the page image.

| NN | Title | File | Listing book pages (PDF) | Lines | Verification |
|----|-------|------|--------------------------|-------|--------------|
| 01 | Fast Fourier Transform | FFT | 11-13 (17-19) | 108 | sample problems A (direct transform of four data pairs), B (inverse transform of a(i)=i+isqrt(-1)) and C (the same from z(t)=t+tsqrt(-1) in lines 510/520), pages 3-7 |
| 02 | Fast Fourier Series/Trigonometric Interpolation | FFSTIN | 23-25 (29-31) | 113 | sample problems A (four data points), B (exp(it), two points) and C (J0-J3(17.5) from 64 points), complex series, pages 16-19 |
| 03 | Attenuated Fourier Series | AFFS | 32-34 (38-40) | 88 | sample problems A and B: real attenuated series, A(0)-A(8) and B(1)-B(7), pages 28-29 |
| 04 | Spherical Harmonics | SPHARM | 41-42 (47-48) | 60 | sample problems A and B: Y(0,2) at (1,2) and Y(1,3) at (2,2), with the out-of-range and review steps, pages 37-38 |
| 05 | Elliptic Integrals | ELINT | 52-54 (58-60) | 84 | sample problems A (complete F(k), E(k) and general el2), B (el2 with k=1E-11) and C (length of an ellipse), pages 45-48 |
| 06 | Bessel Functions: Asymptotic Expansion | BESAE | 59 (65) | 42 | sample problem: J0(17), Y0(17), J11/2(6), Y11/2(6), page 56 |
| 07 | Bessel Functions: Backward Recurrence | BESBR | 64 (70) | 39 | sample problem: J(m,1) for m=0 to 5, page 61 |
| 08 | Gamma Function | GAMMA | 70 (76) | 37 | sample problems A and B: gamma(2) and gamma(2.5), and the keyboard follow-ups with G, pages 66-67 |
| 09 | Error Function | ERF | 75 (81) | 26 | sample problem: erf(.01), erf(1), erf(3), erf(5), page 72 |
| 10 | Legendre Polynomials | LEGEND | 81 (87) | 34 | sample problems A and B: P(5,.5), P(2,.5), P(3,.5) in both forms, and f(.5) from the keyboard, pages 77-78 |

Every example passes on the emulated HP-75: the book's results, displayed as the program
displays them. Not checked: in Fast Fourier Series sample C, the exponent of Imag beta(1)
(the book's `E-12`) is past the end of the display, and the sample (like the book) stops after
Real beta(3) with ATTN. No sample uses that program's real-series path (lines 940-1000).

## Not as printed

None.

## Notes on the book

- **The mark between END and DEF.** On PDF pages 47 (Spherical Harmonics line 100) and 87
  (Legendre Polynomials line 100), `FNA=A @ END DEF` has a small mark in the blank cell between
  END and DEF. The HP-75 lists the END DEF keyword itself, always with a space there, so the
  listings have `END DEF`; the spacing checks ran on copies of the crops with that mark blanked.
- **Fast Fourier Transform**, sample A: the table prints beta(3) as `.25000000003` and
  `.730000000003`; the HP-75 shows `.250000000003` and `.750000000003` (the exact value is
  .25+.75i). Samples B and C print `.0000000001`, `-3.999999999` and `-4.0000000001` for the
  HP-75's `.00000000001`, `-3.99999999999` and `-4.00000000001`. The end prompt is
  `iew again,or` (no space), as line 1050 prints it.
- **Fast Fourier Series:** line 980 is printed `IF 1=N/2 THEN 1000` (the digit 1; `I` was
  probably meant), and line 990's image `"'B(',k,')='k"` has no comma before the last k. Both
  are as printed; no sample runs them. The results are labeled "Real part"/"Imag part"; the
  tables print "Real part of".
- **Attenuated Fourier Series:** the sample A table prints A(5)=4.00000000009E-2 (the digits of
  A(4)'s line); the HP-75 shows 4.00000000002E-2. A(2) and A(3) are printed one digit short
  (.24999999999, .11111111111). The prompt is "Attn. series Real or Complex?" (the tables add
  a colon). The printed line 290 holds sample B's function.
- **Spherical Harmonics:** the sample B table prints Im = 3.5835605032E-2, one digit short of
  3.58356050325E-2. Each result waits for two RTNs (the table shows one).
- **Elliptic Integrals:** the tables print `e12` for `el2` in places, `1.1)` for `1,1)`, `1E23`
  for the displayed `1.E23`, "Trip or General form?" and "Enter parameter a?" for the program's
  prompts. The 1E9 result label is 33 characters, so its `=` falls off the 32-character display.
- **Bessel Functions: Asymptotic Expansion:** the table prints `J(0,17) = .169854252151`
  without its minus sign and `Y(0,17) = -926371984416E-2` without its decimal point; the
  HP-75 shows `-.169854252151` and `-9.26371984416E-2`. The contents print "BESSEL FUNCTION:"
  and the back cover "ASYMTOTIC".
- **Gamma Function:** the sample B table prints gamma(2.5)=1.32924038819; the HP-75 shows
  1.32934038819, the true value, which the book's own final answer 4.18879020475 needs. The
  prompt is "Arg for gamma functn?" (the tables print "function").
- **Legendre Polynomials:** sample A prints `P(5, cos(1.0471975512) =` with a parenthesis missing.

No disc copy was available to cross-check: the transcription rests on the scan, the spacing
check and the worked examples.
