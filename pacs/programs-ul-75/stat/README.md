# Statistics (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-stat-en.pdf
  (item https://literature.hpcalc.org/items/1087), 84 PDF pages, 26,207,845 bytes,
  SHA-256 `175584b56d3c38d5f4cbbaeb5dd5dd98b8acf95211be91cbd1695597c5a2fccc`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Statistics".
- Back cover: "00075-90067 Printed in U.S.A.", reorder no. 00075-13011; undated. Every
  listing reads "REV 11/01/82" (PERMUT: "Rev 11/01/82").
- Book page N is PDF page N + 6. Table of contents on PDF page 5.
- Author, as the table of contents names them: George and Richard Rankin (all nine programs).

The listings are printed by an HP-75 printer, 35 characters a line; each was
read from the scan by eye and its spacing counted cell by cell on the page image.
No disc copy was available to cross-check: the transcription rests on the scan,
the spacing check and the worked examples.

| NN | Title | File | Author | Lines | Listing book pages (PDF) | Example book pages (PDF) | Verification |
|----|-------|------|--------|-------|--------------------------|--------------------------|--------------|
| 01 | Basic One Variable Statistics | BASICS | George and Richard Rankin | 80 | 6-8 (12-14) | 2-3 (8-9) | sample problem: grouped data with the book's deleted entry, then ungrouped data |
| 02 | Coefficient of Correlation | CORR | George and Richard Rankin | 85 | 14-15 (20-21) | 10-11 (16-17) | sample problem, with the book's correction of a wrong value |
| 03 | Probability of Normal, F, t, & Chi-Square Distributions | DISTR | George and Richard Rankin | 43 | 22 (28) | 18-19 (24-25) | sample problems a to d (normal, chi-square, F, t) |
| 04 | Dependent (Paired) t-Test | DEPNDT | George and Richard Rankin | 62 | 27-28 (33-34) | 24 (30) | sample problem, with the book's deleted pair |
| 05 | t Test for 2 Unequal Sized Samples | INDPT | George and Richard Rankin | 71 | 34-35 (40-41) | 30-31 (36-37) | sample problem, with the book's deleted value |
| 06 | Chi-Square Test | CHISQR | George and Richard Rankin | 71 | 41-42 (47-48) | 37-38 (43-44) | sample problem, with the book's corrected value |
| 07 | One-Way Analysis of Variance | ONEAOV | George and Richard Rankin | 100 | 51-53 (57-59) | 45-47 (51-53) | sample problem, with the book's deleted value |
| 08 | Simple Linear Regression | PREDICT | George and Richard Rankin | 82 | 61-63 (67-69) | 55-58 (61-64) | sample problem 1 (raw data, all nine predictions) and 2 (statistics entered) |
| 09 | Permutations and Combinations | PERMUT | George and Richard Rankin | 48 | 69-70 (75-76) | 65-66 (71-72) | sample problems 1) and 2) |

Every example passes on the emulated HP-75: the book's results, displayed as
the programs show them.

The programs show their results with PRINT, which goes to the display on an HP-75
with no printer.

## Not as printed

None.

## Notes on the book

- **Simple Linear Regression, sample problem 2** (PDF page 64): the problem enters the
  mean of Y as 86.8571, but the results it prints (both confidence ranges to the last
  digit) are what the program gives for 86.85; the example enters 86.85. The table's
  "Ayx (Intercept)=48.562", "X=27 Pred.Y=60.74" and "X=150 Pred.Y=155.1989" are
  misprints: the program displays 48.7562, 60.7159 and 115.1989 (each range is the
  prediction -/+ the standard error 6.1146).
- **Simple Linear Regression, sample problem 1:** the problem statement gives 82.427;
  the solution table and the program give 82.4277.
- **Chi-Square Test:** the solution table prints E=50.1005 for cell 2,4; the
  program displays 50.1004 (194*180/697 = 50.10043).
- **Permutations and Combinations, sample problem 2:** the table prints "10C3 = 9880";
  the program displays "40C3 = 9880".
- **Probability of Normal, F, t, & Chi-Square Distributions:** the solution table
  prints "Probability - .051" for "Probability = .051".
- **Dependent (Paired) t-Test:** the description page heads the program "DEPENDT";
  the listing and the instructions name it DEPNDT.
- **Basic One Variable Statistics:** the user instructions (PDF page 10) print
  "upgrouped" for "ungrouped".
- The solution tables write many displays loosely (spacing, case, punctuation, e.g.
  "How many treatments?" for "How many Treatments ?", "Value 3 deleted" for
  "Value 3  ( 76 * 77 ) deleted", "Corr (1:2)" for "Corr.[ 1 : 2 ] ="); the examples
  match the programs' real displays.
- **Coefficient of Correlation, line 520:** `X2=X2+A(X,Y)` is printed without `^2`;
  X2 is not used in the results shown.
