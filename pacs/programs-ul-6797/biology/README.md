# HP-67/97 Users' Library Solutions: Biology

- Manual: `pacs/manuals-ul-6797/hp6797-ul-biology.pdf` (64 PDF pages)
- SHA-256: `51472d27799153cde8e41211d8e2affe6ba5c777ddb02ca8d82f355fc26ecaa4`
- Title (cover, PDF page 1): "HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions Biology"
- Part number and date (back cover, PDF page 64): "Reorder No. 00097-14040 Printed in U.S.A. 00097-90215 Revision B 3-78"
- Book page N is PDF page N + 4. The table of contents is on PDF page 4.

Twelve programs. Every listing is a "97 Program Listing" form carrying an HP-97 printer tape,
so the listings are in `97/` and the `67/` listings are generated twins. Each program fits on
one card side (09's two models share one 189-step card). File names replace the title's
"/" and ":" (not allowed in a file name); the `title:` lines are the Program Title as printed.

| NN | Title | Book pages | Steps | Model | Verification |
|----|-------|-----------|-------|-------|--------------|
| 01 | Demography I: Estimates of Parameters/Rates of Increase | 1-6 | 167 | 97 | FAILING: example p. 3; all pass except f A (book .0552, shown 0.0547) and f B (book 1.0568, shown 1.0562), see below |
| 02 | Demography II: Expectation of Life and Reproductive Value | 7-10 | 71 | 97 | FAILING: example p. 8; all pass except v2 (book 1.595, shown 1.596), see below |
| 03 | Diversity and Equitability Indices | 11-14 | 54 | 97 | example p. 12 |
| 04 | Niche Breadth and Overlap and Shannon's H and Horn's Ro | 15-21 | 178 | 97 | example pp. 17-18 (problems 1 and 2) |
| 05 | Population Size Estimate (Jolly's Method) | 22-25 | 64 | 97 | example p. 23 |
| 06 | Cell Phase and Cycle Times | 26-30 | 73 | 97 | example pp. 27-28 (problems 1-3) |
| 07 | Crossover: Locations/Products | 31-36 | 160 | 97 | example p. 33 (1a, 1b, 2a, 2b; DSP 0 keyed) |
| 08 | Chromosome Cleavage | 37-40 | 108 | 97 | example p. 38 (97 also checks E's printed tape) |
| 09 | Recessive Gene Frequency After Selection, Mutation, and Inbreeding | 41-46 | 189 | 97 | example p. 43 (problems 1-3) |
| 10 | Selection and Gene Frequency | 47-50 | 85 | 97 | example p. 48 ((A), (B), (C)) |
| 11 | Genetic Inference from Truncate Data | 51-54 | 79 | 97 | example p. 52 |
| 12 | Positive Assortative Mating for a Recessive Phenotype | 55-58 | 68 | 97 | example p. 56 |

## Notes

- **01 (FAILING, printed example).** f A iterates r until INT(100 x sum) = 100 (steps 132-134
  are 1 0 0, re-read at 250 dpi). With the sample problem the sum for E's r = 0.0547 is
  already 1.003, so f A stops at once and shows 0.0547, and f B shows 1.0562. The book's
  .0552 / 1.0568 are what a tighter test gives (the sum for r = .0552 is 1.0002). The
  book's values are kept.
- **02 (FAILING, printed error).** v2 is printed 1.595; the program shows 1.596 (v2 = 1.59563
  for r = .0552). E for ages 8 to 0 is given only to two places in the book's table, so those
  displays are not compared; every v is. B and D set DSP 3 / DSP 4, so the book's "10" and
  T = 5.625 are checked as 10.000 and 5.6250 (01's T likewise 5.6250).
- **Illegible cells.** 03 step 039 (35 08, from STO8 and step 041's RCL8), 07 step 003
  (STO6 35 06, read at 300 dpi), 09 step 063 and 10 steps 057, 068, 071 (RCL8 36 08: the tape's
  6 and 8 look alike; settled from the logic). Each has a comment in the listing.
- **Displays not in the book.** Some scripts also check what a data-entry key shows (03's and
  04's counts, 06's totals, 11's n, 10's E echo of n and q'); 05's data-entry line has no
  expected display.
- **04.** Both problems start with CL REG (`f #-53` on the 97, `f #43` on the 67); the 67
  script is hand-written.
- **07.** The Operating Limits say to read the results in DSP 0, so the script keys DSP 0
  first (the 67 script is hand-written: `f DSP DSP 0`); DSP 0 shows a trailing point
  ("34507."). B runs about 30 s on the 97, so each B is followed by `wait: 40`.
- **08.** The book lists nine of the ten C results for pair (1,6); the tenth is run, not
  compared. The 97 script sets the printer to MAN and checks E's printed sequence; the 67
  script is hand-written (no printer; E's ten pauses need a `wait:`).
- **09.** Problems 1-3 run for minutes (about 10 minutes for problem 1), so the scripts use
  `wait:` before the check. The 67 script is hand-written (`h STO` / `h RCL` for STO I / RCL I,
  `h 6` for ABS).
- **12.** R/S iterates about 20 generations to equilibrium; the script waits 90 s.

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 8, 13, 17, 23, 28, 33, 38, 43, 48, 53, 57, 61; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 12 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 01: the first three keys carry two lines each (the f row of the drawing holds them in the key row and a
