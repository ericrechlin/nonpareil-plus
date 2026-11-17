# Chemistry

- Manual: `pacs/manuals-ul-6797/hp6797-ul-chemistry.pdf` (72 PDF pages; book page N is PDF page N+4)
- SHA-256: `89e0df71290d74562604c65af123254e552447cb188df3539c4b625add11682c`
- Title as printed (cover): HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions, Chemistry
- Part number as printed (back cover): Reorder No. 00097-14006, Printed in U.S.A. 00097-90181
- Date: none printed on the cover, back cover or front matter

Twelve programs (table of contents, PDF pages 4-5), one card each. PDF pages 68-71 are blank NOTES pages.

| NN | Title | Book pages | Steps | Model | Verification |
|----|-------|-----------|-------|-------|--------------|
| 01 | pH of Weak Acid/Base Solutions | 1-5 | 111 | 67 | example p. 2 (solutions 1-5, and the alternate 5) |
| 02 | Acid-Base Equilibrium (Diprotic) | 6-10 | 211 | 67 | example p. 7 (keystrokes 1-6) |
| 03 | Weak Acid/Base Titration Curve | 11-17 | 223 | 97 | example p. 14 (all 15 volumes; 97 also checks the printed tape) |
| 04 | Equations of State | 18-23 | 213 | 97 | examples 1-4, p. 20 |
| 05 | Van der Waals Gas Law | 24-28 | 185 | 97 | solutions (1)-(3), p. 25 (97 also checks the printed tape) |
| 06 | Beer's Law and Absorbtivity Calculations | 29-33 | 112 | 67 | example p. 30 (97 also checks the printed a and i) |
| 07 | Activity Coefficients from Potentiometric Data | 34-38 | 138 | 97 | example p. 35 (97 also checks the printed tape) |
| 08 | Crystallographic to Cartesian Coordinate Transformations | 39-43 | 224 | 67 | example p. 40 (solutions 1-7) |
| 09 | Kinetics Using Lineweaver-Burk or Hofstee Plots | 44-48 | 168 | 67 | example p. 45 (both data sets and Ki) |
| 10 | Mixture Viscosities | 49-53 | 197 | 97 | example p. 50 (mu3 keyed as 1754 from the data table, see below) |
| 11 | Vapor Pressure, Bubble and Dew Point Calculation | 54-58 | 168 | 67 | example p. 55 (coefficients, bubble point, dew point, vapor pressure) |
| 12 | Single-Stage Equilibrium Calculation | 59-63 | 160 | 67 | example p. 60 (V/F, then x and y: pauses on the 67, the printed tape on the 97) |

## Notes

- **Printed listing errors fixed from the other column** (each has a comment on the step):
  - 09 step 012 and 014: printed 31 41; written as 31 42 (P<>S, as at steps 004 and 006).
  - 09 step 017: printed 35 25 11; written as 31 25 11 (LBL A).
  - 09 step 168: printed 35 72 (PAUSE); written as 35 22 (RTN, as the KEY ENTRY says).
  - 12 step 074: printed 35 71 00 (F0?); written as 35 71 01 (F1?, as the KEY ENTRY says). f A toggles
    the pause mode in flag 1, and flag 0 is always clear at that step, so F0? would never pause.
- **A KEY ENTRY error kept as printed** (LOOK): 11 step 166 is printed "+" with code 51 (−). The code
  stands: LBL b lowers T by the step for the dew-point loop (LBL 5 raises it), and with 61 (+) the
  example's bubble point does not converge and the vapor pressure ends in Error.
- **LOOK, spelling only**: 01 step 110, "h PAU" is the form's spelling of h PAUSE (35 72).
- **Printed inputs that disagree** (each with a comment in the script):
  - 07: the data table gives the fifth concentration as 0.009138, the keystrokes .0091384. The keystrokes
    are keyed and give the book's r² .9334; 0.009138 gives .9338 (S.E.P. and gamma are the same either way).
  - 10: the data table gives mu3 = 1754 x 10^-7 for N2; the handwritten solution reads like "1759" (the
    same hand's 4 looks like a 9). 1754 is keyed: the program then shows the book's 1714.29912. The Wilke
    formula of page 49, evaluated independently, gives 1714.29912 for 1754 and 1718.13873 for 1759, which
    is also what the program shows with 1759.
  - 05 (3): the problem statement prints b = .2661; the solution keys .02661, which is keyed.
- **Display format.** The book types several results as "1.80000X10^-5", "1.00X10^-4" and so on (01, 06), or
  "308.8" (11, under FIX 2). The scripts expect what the display shows; each such case has a comment.
- **04, mode toggle.** f A toggles ideal gas / Redlich-Kwong and shows the mode. The book's keystrokes ("f A f A",
  then "f A" in each later example) start from an unstated state; from power-on, the script presses f A until the
  book's mode shows, and checks each press.
- **Long runs.** 03, 05 (67), 06 (67), 07 (67), 10, 11 and 12 run longer than a steady-display check waits
  (Newton or trial-and-error loops, or -x- pauses on the 67); their scripts use `wait:` before the check.
- **Printer output.** The 97 scripts of 03, 05, 06, 07 and 12 check the printed tape with the printer in MAN. The
  67 scripts are hand-written without print: lines (PRTX / -x- are pauses there). 03 is an HP-97 listing whose
  form says an HP-67 user should delete the PRTX at step 008 and the PRTX, SPC at steps 133-134; the listing is
  transcribed as printed and the generated HP-67 twin keeps them (-x- pauses).
- **Hand-written 67/97 scripts** where keys differ: 03 (SF 0), 04 (1/x), 06, 07, 11 (STO I, P<>S) and 12.
- **Labels used twice.** 03 has two LBL C (steps 001 and 220): C finds the next one, so it alternates between
  acid (0) and base (1) mode. 08 has two LBL 1 and two LBL 3. These are as printed.

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 7, 12, 19, 25, 30, 35, 40, 45, 50, 55, 60, 65; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 12 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 02: the third f label is a sign like ≐ followed by ?.
- 04: the sign before each n label is a small diamond drawn with crossing arrows; read as ◇.
- 06: hand lettering; the third f label runs across the third and fourth columns.
- 08: the fourth f cell is three lines (12→D12, 13→D13, 23→D23).
- 10: hand lettering in a small hand; the M and X sit above the second and third labels.
- 11: the five upper labels are boxed; the third may read ΔΣ or ΔE.
