# Test Statistics (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-teststat-en.pdf
  (item https://literature.hpcalc.org/items/1088), 92 PDF pages, 28,557,329 bytes,
  SHA-256 `c0961f9eba1a2f0b7c2e631243f114daf94d2dbfd7c48d151f675a78ffaf81e6`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Test Statistics".
- Back cover: "00075-90076 Printed in U.S.A.", reorder no. 00075-13012; undated. Every
  listing reads "REV 11/01/82" (KENDALL and INTRAC: "Rev 11/01/82").
- Book page N is PDF page N + 6. Table of contents on PDF page 5.
- Author, as the table of contents names them: George and Richard Rankin (all eleven programs).

The listings are printed by an HP-75 printer, 35 characters a line; each was
read from the scan by eye and its spacing counted cell by cell on the page image.
No disc copy was available to cross-check: the transcription rests on the scan,
the spacing check and the worked examples.

| NN | Title | File | Author | Lines | Listing book pages (PDF) | Example book pages (PDF) | Verification |
|----|-------|------|--------|-------|--------------------------|--------------------------|--------------|
| 01 | One Sample Test Statistics for the Mean | ONESAM | George and Richard Rankin | 61 | 5-6 (11-12) | 2 (8) | sample problem, with the book's deleted datum |
| 02 | Kendall's Coefficient of Concordance | KENDALL | George and Richard Rankin | 59 | 12-13 (18-19) | 8-9 (14-15) | sample problem, with the book's deleted rank |
| 03 | Correlation Coefficient Test | CORRTEST | George and Richard Rankin | 42 | 18-19 (24-25) | 15 (21) | sample problem |
| 04 | Intraclass Correlation Coefficient | INTRA | George and Richard Rankin | 96 | 28-30 (34-36) | 22-24 (28-30) | sample problem: all set means and results, with the book's deleted value |
| 05 | Kruskal-Wallis Statistic | KRUSKA | George and Richard Rankin | 114 | 38-40 (44-46) | 32-34 (38-40) | sample problem, with the book's deleted value |
| 06 | Mann-Whitney U-Test | MANN | George and Richard Rankin | 103 | 47-49 (53-55) | 42-43 (48-49) | sample problem: ranks, U and Z, with the book's deleted item |
| 07 | Fisher's Exact Probability | FISHER | George and Richard Rankin | 57 | 54-55 (60-61) | 51 (57) | sample problem: exact probability and Prob.(1) to (5) |
| 08 | 2-Factor Analysis of Variance | AOV2F | George and Richard Rankin | 93 | 63-65 (69-71) | 58-60 (64-66) | sample problem: all cell means and results, with the book's deleted value |
| 09 | Bartlett's Chi-Square Statistic | BARTLETT | George and Richard Rankin | 47 | 70-71 (76-77) | 67 (73) | sample problem, with the book's deleted sample |
| 10 | Differences Among Proportions | DIFF | George and Richard Rankin | 57 | 76-77 (82-83) | 73 (79) | sample problem, with the book's deleted sample |
| 11 | Data Transformations | TRANS | George and Richard Rankin | 64 | 83-84 (89-90) | 79-80 (85-86) | sample problem 1) standard scores and 2) T scores, with the book's deleted item |

Every example passes on the emulated HP-75: the book's results, displayed as
the programs show them.

The programs that show their results with PRINT (ONESAM, KRUSKA, BARTLETT, DIFF,
TRANS) show them on the display on an HP-75 with no printer.

## Not as printed

None.

## Notes on the book

- **File names.** Three listings name themselves differently in line 10 from the name the
  instructions tell the user to run: INTRA (line 10: "INTRAC"), KRUSKA (line 10: "KRUSKAL")
  and AOV2F (line 10: "ANOVA2F"). The files here take the instructions' `Run "..."` names.
  MANN's listing names no file; the instructions and the problem statement say MANN.
- **Fisher's Exact Probability, line 400** prints `FNF(C+1)` where the description's formula
  has (c+i)!. The line ships as printed: the book's sample results (.01467, .05705, .13691,
  .1867, .12446, .02872) are what the line as printed gives, and the example checks them.
- **Kruskal-Wallis Statistic:** the solution table (PDF page 39) types 93 for treatment 4,
  subject 1; the problem's data table has 78, and the book's H = 25.46437 is what the
  program gives with 78. The example enters 78.
- **Intraclass Correlation Coefficient:** the solution table (PDF page 29) prints
  "Error DF = 8 SS = 260"; the program displays SS= 44 (Error MS 5.5 = 44/8; 260 is the
  total SS). The table also prints "Set 2 Subject 2?" for set 8.
- **2-Factor Analysis of Variance:** the solution table prints "[2,1] Mean = 7.3333"; the
  program displays 7.33333.
- **Bartlett's Chi-Square Statistic:** the solution table types "C C" to delete; the user
  instructions type "C,C" (the program reads two strings); the example types C,C.
- **Differences Among Proportions:** the solution table prints "Chi-square = 16,50082"
  for 16.50082.
- **Data Transformations:** the solution table prints "Std. score transformation",
  "T score transformation" and "Trn = 59,63198"; the program displays
  "Std.score   transformation", "T-score     transformation" and 59.63198.
- The solution tables write many displays loosely (spacing, case, punctuation, e.g.
  "How many observers (K)?" for "How many observers (K) ?", "W = .1619" for "W= .1619",
  "Mean = 17.625 Std. = 7.51561" for "Mean=  17.625 SD.=  7.51561"); the examples match
  the programs' real displays.
- ONESAM and TRANS prompt with the HP-75's mu and sigma characters (CHR$(12), CHR$(9));
  the examples match the text around them.
- The text layer of PDF page 71 (the last listing page of 2-Factor Analysis of Variance)
  is upside down; the page image is upright.
