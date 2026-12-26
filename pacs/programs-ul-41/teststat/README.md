# HP-41 Users' Library Solutions: Test Statistics

- Manual: `pacs/manuals-ul-41/hp41-ul-teststat-en.pdf`
- SHA-256: `ebffb16cd7c7b86f2bf561080a0362ac713e74b080846377bd33fdc9976560c0`
- Title: HP-41 Users' Library Solutions: Test Statistics. Part number and date as printed on the back cover:
  00041-90082 Rev B 7/82.
- Book page n is PDF page n + 6. The contents run over two pages (PDF pages 5 and 6): 12 programs.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | One Sample Test Statistics for the Mean | 1-5 | 45 | 009 | script | ok |
| 02 | Test Statistics for the Correlation Coefficient | 6-9 | 75 | 003 | script | ok |
| 03 | Differences Among Proportions | 10-16 | 98 | 010 | script | ok |
| 04 | Behrens-Fisher Statistic | 17-22 | 65 | 010 | script | ok |
| 05 | Kruskal-Wallis Statistic | 23-28 | 76 | 006 | script (all 33 ranks keyed) | ok |
| 06 | Mean-Square Successive Difference | 29-33 | 61 | 009 | script | ok |
| 07 | The Run Test for Randomness | 34-39 | 59 | 009 | script | ok |
| 08 | Intraclass Correlation Coefficient | 40-46 | 117 | 010 | script (all 16 values keyed) | ok |
| 09 | Fisher's Exact Test for a 2 x 2 Contingency Table | 47-54 | 105 | 009 | script (table rearranged as in the book) | ok |
| 10 | Bartlett's Chi-Square Statistic | 55-60 | 97 | 009 | script | ok |
| 11 | Mann-Whitney Statistic | 61-72 | 208 | 006 (Option I) / 007 (Option II) | script (Option I with the correction, Option II with both corrections) | ok; 41cx script (375 bytes) |
| 12 | Kendall's Coefficient of Concordance | 73-85 | 91 | 007 | script | ok |

All twelve programs have a worked example, so none is formula-settled. `ul_41.py check teststat` is clean:
raw files current, ROM listings agree, keyed entry agrees, scripts pass. There are no known differences
(no worked example fails) and no printed errors in the listings.

## Notes

- Files 09 and 10 are named without the apostrophe (`Fishers`, `Bartletts`); the programs' own texts are `FISHERS TEST`
  and `BARTLETTS` as printed.
- 03 steps 17-20: the tape prints the counter texts `"N"`, `"X"` as shown; step 91 `"⊢"` and 93 `"⊢ ?"` are append
  markers as printed. 12 step 47 is the lone `"⊢"` line, as printed.
- 04 step 50 `"d"` and 09 steps 09-22 (`"a?"`..`"d?"`) are lower case as printed.
- 11 is printed in a slightly different style (mixed-case comments, printer lines). The tape is read as: step 16
  `"RANK = "` (the closing quote wraps to the next line, so there is a trailing space), steps 54, 57, 108, 111
  `"F1 = "`, `"F2 = "`, `"N1 = "`, `"N2 = "`; step 85 `"⊢  "` (two spaces: ⊢ and the closing quote are 4 character
  cells apart at 500 dpi) and step 173 `"⊢   R="` (three spaces, R is the 6th cell) are read from the character
  pitch and agree with the printer output in the book (`3  100 DELETED`, `F=3.0   R=4.5`). Steps 09 and 120
  contain the up-arrow character (`"⊢:F1↑F2?"`, `"⊢:F↑R?"`). The display checks use `^` for that arrow.
  The script runs without the printer module (flag 55 clear, the book's no-printer display column); the program
  uses ADV (an 82143A function) only on the printer path.
- Book display typos (the listings and the keyed runs are as printed): 07 shows `NO. OF RUNS?` in the example
  while the listing has `"NO. OF RUNS ?"`; 09 shows `PO=` for `P0=`; 10 shows `S6SQ?` while the listing has `"S"` +
  number + `"⊢ SQ?"`; 11 shows `u=175.0000` while the program prints `U=`. The scripts expect what the calculator shows.
- 12: W=10.00 for the book's data is what the book prints (the data are not 1..n rankings, so W is not in 0..1); the
  program shows the same value.
