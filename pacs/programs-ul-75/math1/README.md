# Math I (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-math1-en.pdf
  (item https://literature.hpcalc.org/items/1083), 72 PDF pages, 21,149,420 bytes,
  SHA-256 `c5b968cc7d2774042e34acec3b1575f5240d59dd8d31f6fc53f30ffb68cf60e8`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Math I".
- Back cover: "00075-90061 Printed in U.S.A.", reorder no. 00075-13003; undated. Every
  listing reads "Revision 11/01/82".
- Book page N is PDF page N + 6. Table of contents on PDF page 5.
- Authors, as the table of contents names them: Dennis Corliss (programs 1-8) and
  Robert Heckendorn (program 9).

The listings are printed by an HP-75 printer, 35 characters a line; each was
read from the scan by eye and its spacing counted cell by cell on the page image.

| NN | Title | File | Listing book pages (PDF) | Lines | Verification |
|----|-------|------|--------------------------|-------|--------------|
| 01 | Simultaneous Linear Equations | CROUT | 7-8 (13-14) | 95 | sample problem, pages 2-3 |
| 02 | Quadratic Equation | QUAD | 13-17 (19-23) | 199 | sample problem 1) and 2), pages 10-11 |
| 03 | Parabolic Equations | PARABO | 22 (28) | 42 | sample problem 1) and 2), pages 19-20 |
| 04 | Roots of Polynomials | ROOTS | 27-29 (33-35) | 146 | sample problem 1) and 2), pages 24-25 |
| 05 | Triangle Solutions | TRIANG | 37-39 (43-45) | 113 | sample problem 1) SSS and 2) ASA, pages 32-34 |
| 06 | Polygon Area | POLYGN | 44 (50) | 41 | sample problem, pages 41-42 |
| 07 | Hyperbolic Functions | HYPER | 49-50 (55-56) | 64 | sample problem 1) and 2), pages 46-47 |
| 08 | Complex Trigonometric Functions | COMPLEX | 55-56 (61-62) | 64 | sample problem 1) and 2), pages 52-53 |
| 09 | Prime Factorization | FACTOR | 61-62 (67-68) | 42 | sample problem, all three numbers, pages 58-59 |

Every example passes on the emulated HP-75: the book's results, displayed as
its tables show them.

## Not as printed

- **HYPER, lines 80 and 100.** The printed listing (PDF page 55) keys the inverse
  functions with I: `'Function (I)SCT?'` and `ON POS(' S C TISICIT',F$)`. The book's
  own description, instructions and worked example (PDF pages 51-53) use A
  (`Function (A)SCT?`, "AS = inverse hyperbolic sine", example step 5 types `AC`);
  with the lines as printed, `AC` matches nothing and the program asks again. The
  two lines ship with A (`' S C TASACAT'`), so the book's example runs; the entry's
  note says so.

## Notes on the book

- **Prime Factorization:** the problem statement (PDF page 64) asks for 976142;
  the solution table enters 9736142 and shows its factors (2, 13, 439, 853). The
  example enters 9736142.
- **Hyperbolic Functions:** the solution table prints `SIHN(3.5)`; the program
  displays `SINH(3.5)=16.5426272877`.
- **Quadratic Equation:** the two foci display as (4.84,0) and (-4.83,0), as in the
  book: FND, `IP(X*100+.5)/100`, rounds a negative value toward zero.
