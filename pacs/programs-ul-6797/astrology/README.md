# Astrology

- Manual: `pacs/manuals-ul-6797/hp6797-ul-astrology.pdf` (64 PDF pages; book page N is PDF page N+4)
- SHA-256: `91bcdf7c168d286430e9ebcb963b21f7a09044c4fde8be6986840599c2472b0a`
- Title as printed (cover): HEWLETT-PACKARD Users' Library Solutions, Astrology
- Part number as printed (back cover): Reorder No. 00097-14014, Printed in U.S.A. 00097-90189
- Date as printed (back cover): Revision B 1-78

Eleven programs (table of contents, PDF page 3), each on one card.

| NN | Title | Book pages | Steps | Model | Verification |
|----|-------|-----------|-------|-------|--------------|
| 01 | Astro 1 - Mean Obliquity of the Ecliptic and Greenwich Sidereal Time | 1-5 | 203 | 67 | example p. 2 |
| 02 | Astro 2 - Moon's Ascending Node, Nutation, and SVP | 6-10 | 178 | 67 | example p. 7 (after 01, loaded with load:) |
| 03 | Astro 3 - Local Sidereal Time, Geocentric Latitude, MC and Ascendant | 11-15 | 113 | 67 | example p. 12 (after 01, 02), tropical and sidereal |
| 04 | Mundoscope, Regiomontanus | 16-20 | 137 | 97 | example p. 17 (after 01-03): three bodies, counterclockwise and clockwise; also from ecliptic coordinates (E, C) |
| 05 | Mundoscope, Campanus | 21-25 | 140 | 97 | example p. 22 (after 01-03): three bodies, counterclockwise and clockwise; also from ecliptic coordinates (E) |
| 06 | House Cusps - Placidus Method (Exact) | 26-30 | 159 | 67 | example p. 27 (after 01-03): cusps 10-3, tropical and sidereal |
| 07 | House Cusps - Regiomontanus Method | 31-35 | 176 | 67 | example p. 32 (after 01-03): standard, 8-fold and 12-fold, tropical and sidereal |
| 08 | House Cusps - Campanus Method | 36-40 | 183 | 67 | example p. 37 (after 01-03): standard, 8-fold and 12-fold, tropical and sidereal |
| 09 | House Cusps - Topocentric Method | 41-45 | 191 | 97 | example p. 42 (after 01-03): standard, 8-fold and 12-fold, tropical and sidereal |
| 10 | House Cusps - Koch (GOH) Method | 46-50 | 209 | 97 | example p. 47 (after 01-03): standard, 8-fold and 12-fold, tropical and sidereal |
| 11 | Astrological Horoscope Construction | 51-57 | 224 | 67 | FAILING: example p. 53 (data card keyed from p. 54); RAMC, MC (97 tape), vertex and coefficient pass; the ascendant shows 248.0128521 where the book prints 248.0128522, see below. D and E (planets' places) have no example |

## Notes

- **A chain of programs.** 02 uses what 01 leaves in the registers, and 03-10 use what 01-03 leave
  (T, the obliquity, the latitude, the MC right ascension, SVP). Each script runs the earlier
  programs' own examples first (the same date and place throughout the book) and loads the next
  program with `load:` (registers kept, as reading its card does). After each load the script
  keys that card's SET STATUS (FIX n, flags), which a program card carries.
- **Latitude for 04 and 05.** Their sample problems say phi = 37N20 "will approximate these
  results", so Astro 3 is run without the geocentric-latitude step (B, no R/S). With 37°08'52"
  the minutes differ. 06-10 say "execute the sample problem in Astro 3", so the R/S is included.
- **Book values settled from the other columns** (both are printed; the script follows the cells
  that agree, with a comment):
  - 04, clockwise Sun: the book prints 161°39'05" above "1 Libra 39'05"" (sign 7, 181°39'05");
    the program gives 181°39'05".
  - 10, cusp 2 (tropical): the book prints 228°05'32", sign 8 and "16 Scorpio 05'32""; 228° is
    18 Scorpio, and the program gives 18°05'32".
  - 09, cusp 8 (tropical) deg-in-sign: read as 26°28'38" (the writer's open 8; the degree cell
    reads 266°28'38").
  - 07: the book prints 113°35'60" and 23°35'60" (sic); the program shows the same.
- **11 FAILING.** The listing is as printed (re-read against PDF pages 60-61). The ascendant shows
  248.0128521 on both models; the book prints 248.0128522. The exact value from the book's own
  inputs and constants is 248.01285214, so the book's last digit is likely its own rounding. The
  book's value is kept.
- **Data card (11).** The registers are keyed from the "Data card values" list on p. 54. The 97
  script checks the printed RAMC and MC with the printer in MAN; the 67 script, hand-written,
  checks only the steady displays (the ascendant, the vertex, and RCL 0).
- **Error stops.** 03, 04 and 05 have no LBL 0: GTO 0 ends a routine with "Error" on purpose (the
  LABELS box marks 0 "Error"); 06 uses the same for an impossible latitude. 02 has an error routine
  (LBL 3) for a second f E.
- **LOOK notes.**
  - 06 step 027: the form writes "G →R"; the code 32 73 is D→R (degrees to radians). Commented.
  - 11 steps 096 and 174: typed "X<Y?" for the code 32 71 (x≤y). Commented.
  - 11 is typed: its "X" (multiply) is written ×, and its hollow "<" in "X<0?" as <.
  - The handwritten 67 forms (01-03, 06-08) write "↑" for ENTER↑, "H←" for HMS→ and "R←" for →R;
    the checker accepts these.
- **Steps never run by the examples.** 01's Julian-calendar branch (LBL 9, dates before 1582),
  03's f a, 04/05's f a, f b, f d, f e, and 11's D and E.

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 7, 12, 17, 22, 27, 32, 37, 42, 47, 52, 59; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 11 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 01: the second cell reads →ε_{o}; R_{a}; T in a small hand (the subscripts are the least clear).
- 02: the lunar-node sign and the subscript j are small; each of the two cells is three lines in the drawing.
- 03: the first four cells are three lines each; [B] and [R/S] are boxed keys.
- 04: the first letter of the third f cell (BMC, MC?) and the λ of the last cell.
- 11: the date range is drawn at the right of the title row; "Sidereal Time", "Mid-Heaven" and "Ascendant" are three lines in the first cell.
