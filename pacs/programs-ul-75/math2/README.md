# Math II (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-math2-en.pdf
  (item https://literature.hpcalc.org/items/1084), 84 PDF pages, 23,921,559 bytes,
  SHA-256 `d085682b83106388d5859d534f7f7e263c1f7fb91f96edcd9d049f2a098dd155`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Math II".
- Back cover: "00075-90062 Printed in U.S.A.", reorder no. 00075-13004; undated. Every
  listing reads "Revision 11/01/82" or "11/01/1982".
- Book page N is PDF page N + 6. Table of contents on PDF pages 5-6.
- Author (table of contents): Frank Flaherty, all ten programs.
- The book does not name the programs' files: the names below are chosen for the
  Program Library (at most six letters, after each program's title).

No disc copy was available to cross-check: the transcription rests on the scan,
the spacing check and the worked examples.

The listings are printed by an HP-75 printer, 35 characters a line; each was
read from the scan by eye and its spacing checked cell by cell on the page image.

| NN | Title | File | Listing book page (PDF) | Lines | Verification |
|----|-------|------|-------------------------|-------|--------------|
| 01 | Midpoint Rule for Integration | MIDPT | 7 (13) | 30 | sample problems A-C, pages 2-4 |
| 02 | Trapezoidal Rule for Integration | TRAP | 14 (20) | 31 | sample problems A-C, pages 9-11 |
| 03 | Romberg Rule for Integration | ROMBRG | 23-24 (29-30) | 58 | sample problems A-D, pages 17-20, with the last rows of A and B |
| 04 | Simpson's Rule for Integration | SIMPSN | 31 (37) | 40 | sample problems A-C, pages 26-28 |
| 05 | Newton-Cotes Rule for Integration | NEWTCO | 38 (44) | 38 | sample problems A-C, pages 33-35 |
| 06 | Euler's Method | EULER | 45 (51) | 35 | sample problems A-C, pages 40-42 |
| 07 | Newton's Method | NEWTON | 53 (59) | 35 | sample problems A-D (all three roots of D), pages 47-50 |
| 08 | Trapezoidal Rule for Ordinary Differential Equations | TRAPDE | 60 (66) | 36 | sample problems A-C, pages 55-57 |
| 09 | Runge-Kutta | RUNGE | 67 (73) | 39 | sample problems A-C, pages 62-64 |
| 10 | Contraction Mapping | CONTRA | 75 (81) | 30 | sample problems A-D (three roots in C), pages 69-72 |

Every sample problem changes the program's function line first (line 80, 90, 100,
130 or 140), as the book's instructions say; the listing ships with the function
of the book's last sample problem, as printed. Every example passes on the
emulated HP-75: the book's results, as its tables show them, except as noted.

## Not as printed

None: every listing is as printed.

## Notes on the book

- **Simpson's Rule, sample problem C:** the book prints `Mdpt approx =10.82825`;
  the program displays 10.828125, the exact midpoint sum for 8 subintervals, which
  the book's own Simpson value needs ((T+2M)/3 = 10.8333333333 with T = 10.84375).
- **Romberg Rule, sample problems A and B:** viewing the last row of the
  extrapolation takes one RTN more than the table shows, after `t(5,6)` (line 520
  waits for a key too).
- **Runge-Kutta, sample problem B:** the table prints `90 DEF FNF(X)=...`; the
  program calls FNF with x and t, so the line is typed as `DEF FNF(X,T)=...`.
  Sample problem C's second x-value is printed with a repeat bar over 0099: the same
  .009900990099 (1/101) as the first.
- **Trapezoidal Rule for ODE, sample problem C:** with 100 subintervals the result,
  2.78826181824E154, is wider than the display, which shows its end.
- The sample tables show the banners as `***MIDPOINT RULE***` and so on; the
  programs display them spaced out (`* * * MIDPOINT RULE * * *`).
