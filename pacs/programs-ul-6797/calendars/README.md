# Calendars

- Manual: `pacs/manuals-ul-6797/hp6797-ul-calendars.pdf` (80 PDF pages; book page N is PDF page N+4)
- SHA-256: `bb38dcfbd52b9b213c4471385bdc66018e9fb3a99856b0db4112ed3c9486c393`
- Title as printed (cover): HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions, Calendars
- Part number as printed (back cover): Reorder No. 00097-14024, Printed in U.S.A. 00097-90199
- Date: none printed on the cover, back cover or front matter

Thirteen programs (table of contents, PDF page 4). Program 09 is on two cards, so there are 14 listings.

| NN | Title | Book pages | Steps | Model | Verification |
|----|-------|-----------|-------|-------|--------------|
| 01 | Calendar Date/Julian Date Conversion | 1-6 | 222 | 97 | example p. 3 (problems 1-4) |
| 02 | Days to Dates and Dates to Days; Day of Week | 7-12 | 207 | 97 | examples pp. 8-9 (solutions 1-10) |
| 03 | Day of Year - Day of Week | 13-17 | 211 | 97 | example p. 14 (solutions 1-5; 97 also checks the printed tape) |
| 04 | Number of Weekdays Between Two Dates | 18-21 | 92 | 97 | example p. 19 (problems 1-7) |
| 05 | In What Year Is a Given Date an M-Day? | 22-25 | 95 | 97 | FAILING: example p. 23, problems 2 and 4 pass; 1, 3 and 5 (months after February) give other years, see below |
| 06 | Number of M-Days Between Two Dates and N-th M-Day of the Month | 26-32 | 172 | 97 | examples pp. 28-29 (problems 1-7) |
| 07 | Holidays | 33-37 | 123 | 97 | example p. 34 (problems 1-16) |
| 08 | Easter - Ash Wednesday - Religious Holidays | 38-42 | 208 | 97 | example p. 39 (registers keyed from p. 40 in place of the data card) |
| 09a | Complete Maya Calendar (card 1) | 43-52 (listing 49-50) | 224 | 67 | examples pp. 45-46: solutions (1), (2), (4), (6), and the card 1 tail of (3) |
| 09b | Complete Maya Calendar (card 2) | 43-52 (listing 51-52) | 203 | 67 | example p. 45: the card 2 part of solution (3); C, D, E, e have no example |
| 10 | Mohammedan (Islam) - Gregorian Calendar Conversion | 53-57 | 222 | 97 | example p. 54 (both problems and the 8 extra date pairs; registers keyed in place of the data card) |
| 11 | Chinese Years To/From Gregorian Years | 58-62 | 95 | 97 | example p. 60, problems (1)-(5); FAILING on the 97 only: (5) shows "Error ." where the book prints "Error" |
| 12 | Biorhythm - Biological Cycles | 63-67 | 224 | 67 | example p. 64; FAILING on the 97 only: the last R/S shows "Error ." where the book prints "Error" |
| 13 | New Moon and Full Moon Day of Month | 68-72 | 221 | 97 | example p. 69, problems (1)-(2) (registers keyed from p. 70 in place of the data card; 97 also checks the printed tape) |

## Notes

- **Display format.** Some typed solutions in the book do not use the display format the program sets. In those cases the scripts expect the display the program produces, and each one has a comment giving the book's text. The values are unchanged; only the decimals differ.
  - 01: the book prints "2440588.00" after DSP 0.
  - 02, 04, 05, 09b, 12: the book prints integers where FIX 2 or DSP 0 is in force.
  - 10: the book prints the Julian day as "2441041." under FIX 6.
- **Misprinted inputs.** These were keyed as the problem statement gives them, each with a comment:
  - 01, problem 2: keyed 1940.0828 and 1975.0828; the book prints 1970.0828 and 1975.0825.
  - 10: keyed 11.011389 and 12.121977; the book prints 11.101389 and 12.111977.
  - 13: the statement says November 1966, but the solution keys 11.1969. The script follows the solution.
- **Printed listing errors.** Each was fixed from the other column and commented on the step:
  - 09b step 178: printed 31 25 15; written as 32 25 15 (LBL e).
  - 12 step 047: printed 33 83; written as 31 83 (f INT).
  - 12 step 189: printed 23 03; written as 22 03 (GTO 3).
- **Two cards (09).** Solution (3) needs card 2 and then card 1 in one run. That cannot be scripted, so 09b checks the card 2 part, and 09a starts the card 1 tail from the book's intermediate 15039.
- **Data cards.** 08, 10 and 13 read their constants from a data card. The scripts key the book's printed register values instead.
- **Printer output.** The 97 scripts of 03, 08, 09a, 10 and 13 check the printed tape with the printer in MAN. The 67 scripts are hand-written without print: lines and wait while PRTX/-x- pauses.

- **05 is shipped as printed, with a note that three of its examples do not come out.** Evidence:
  - The trace: routine A for a month after February ends `011 GTO0` not taken, `012 CLX`
    (X = 0, stack lift disabled), `013 *LBL1`, `014 2`, `015 .`, `016 6`, `017 ×`. The
    program needs 2.6 to replace the cleared X, so that × multiplies m+11 in Y. On the
    emulated ROM, `*LBL1` re-enables stack lift, so 2.6 is pushed and × gives 2.6 × 0.
  - The same with nothing else around it (HP-97, 2026-11-16): `*LBLA CLX *LBL1 2 RTN`,
    run as 5 ENTER 7 A, leaves 0 in Y (lift re-enabled at the label). Without the label,
    `*LBLA CLX 2 RTN` leaves 5 in Y.
  - The book's answers are the true ones: May 11 was a Sunday in 1952, 1958, 1969, 1975,
    1980. The program gives 1957, 1963, 1968, 1974, 1985 (problem 1), 2002 for the book's
    2005 (problem 3), and 1928, 1934, 1945, 1951, 1956 for 1931, 1936, 1942, 1953, 1959
    (problem 5). Problems 2 (August: [2.6 × 19] = 49, a multiple of 7) and 4 (February,
    the *LBL0 path) are unaffected and pass.
  - Reading (2026-11-16): the 67 and 97 run HP's dumped microcode, so the label's
    effect on stack lift is the real ROM's. The likeliest cause is a real bug the program
    inherited from the HP-65 version. It has not been tried on a real 67/97. The program
    and its card are in the libraries with a note, so that others can check or correct it.

- **05 FAILING.** The listing is exactly as printed (re-read against PDF page 29). For months after February, routine A runs `012 CLX` and then goes through `013 *LBL1` before keying 2.6. On the emulated ROM, the label step re-enables stack lift, so 2.6 is pushed instead of replacing the cleared X, and the month term becomes 0.
  - Problems 2 (August) and 4 (February) still pass. August's month term is a multiple of 7, and February takes the *LBL0 path.
  - Shown instead of the book's values:
    - Problem 1: 1957/1963/1968/1974/1985 (book: 1952/1958/1969/1975/1980).
    - Problem 3: 2002 (book: 2005).
    - Problem 5: 1928/1934/1945/1951/1956 (book: 1931/1936/1942/1953/1959).
  - The book's values are kept. Either the program has a real HP-67/97 bug (it came from an HP-65 program), or the emulator mishandles stack lift on a label step.
- **11 and 12 FAILING on the 97.** The book prints "Error". The emulated HP-97 shows "Error ." with the decimal point lit; the HP-67 shows "Error" and passes. The book's value is kept.
- **LOOK notes.** 09a, 09b and 12 are HP-67 handwritten forms, and their spellings don't match the ROM mnemonics: "h ST I", "STO (i)", "f DSZ", "f -x-", "↑", "h RC I", "f R←", "f H←". The codes are right, and each step has a comment.

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 8, 14, 19, 24, 28, 34, 39, 44, 51, 52, 59, 65, 69, 74; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 14 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 03: "Store Constants" is underlined above P?; FAL-12 sits at the right of the title row.
- 10: MOHAMMEDAN and GREGORIAN are headings drawn in brackets over the first two and last two keys.
- 11: the first two labels are drawn with dashes (or arrow shafts): G--- C and G----C.
- 12: hand lettering.
