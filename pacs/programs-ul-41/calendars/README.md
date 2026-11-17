# HP-41 Users' Library Solutions: Calendars

- Manual: `pacs/manuals-ul-41/hp41-ul-calendars-en.pdf`
- SHA-256: `ad2f954574079f37c81cc049943026229c527622bb120f068b3d2f1e395666f9`
- Title: HP-41 Users' Library Solutions: Calendars. Part number and date as printed on the back cover:
  00041-90145 Rev. E 5/83.
- Book page n is PDF page n + 4.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Calendar Date/Julian Date Conversions | 1-8 | 141 | 007 | script (JUL, CAL) | ok |
| 02 | Day of Year - Day of Week | 9-16 | 204 | 011 | script (both examples) | ok; script on 41cx (size, below) |
| 03 | Number of Weekdays Between Two Dates | 17-23 | 132 | 004 | script (both examples, printer tape) | ok; needs `82143a.mod` (PRA) |
| 04 | In What Year Is a Given Date an M-Day? | 24-28 | 98 (no END printed) | 002 (example says 001) | script | ok; printed SIZE error (below); ROM-listing check: tool limit |
| 05 | Number of M-Days Between Two Dates, and the N-th M-Day of the Month | 29-36 | 184 | 005 | script (both examples) | ok; script on 41cx |
| 06 | Holidays | 37-44 | 115 | 000 | script (both examples) | ok |
| 07 | Religious Holidays | 45-52 | 163 | 012 | script (both examples) | ok; script on 41cx |
| 08 | Chinese Years To/From Gregorian Years | 53-58 | 93 | 009 | script (both examples) | ok; ROM-listing check: tool limit |
| 09 | New Moon and Full Moon Day of Month | 59-67 | 239 | 026 | script (both examples) | ok; script on 41cx; the book says it needs an extra memory module |
| 10 | Calendar Printout | 68-75 | 331 | 043 | script (both examples, printer tape) | ok; script on 41cx; needs `82143a.mod` and, in the book, two memory modules |

All ten programs have a worked example, so none is formula-settled. Every example value in the book is
reproduced (Julian Day 2,444,059, 185 DAY / 180 DAYS / WED, 199.0 WEEKDAYS / FRI, 1952 1958 1969 1975,
10436 TIMES and 6-13-1984, 9-1-1980, Easter 4.061980, R:3 C:9 and 1975, 11-18-1979 and 1-27-1956, and
the printed calendars).

## Printed errors and oddities (listings kept as printed)

- 04: the example keys SIZE 001, but the program stores into R01 (STO 01 at step 05). The User Instructions and the
  registers page print SIZE 002; the script keys 002 (with 001 the 41 shows NONEXISTENT at the first STO).
  No END is printed; the compiler adds one.
- 03 steps 05 and 09 print `"DATE 1?"` and `"DATE 2?"` (no space); the book's example display shows `DATE 1 ?`.
  The 41 shows what the listing says; the script expects `DATE 1?`.
- 08 steps 46 and 49 print `"ROW ?"` and `"COLUMN ?"`; the example shows `ROW?` and `COLUMN?`. The script expects the
  listing's form. Step 37 is `"  R:"` (two spaces), so the result shows as `R:3 C:9`.
- 07 prints `LBL 04` at steps 115 and 118 (both kept; a jump to 04 takes the first).
- 10: the leading spaces of the month-name texts and of steps 11, 40, 154 and 235 are measured from the character
  cells of the 250 dpi scan (a space is invisible); month names are centred on the 24-column tape, which agrees.
- 03 and 10 are marked as needing the printer; with the 82143A present the book's trailing `[R/S]` (footnote on
  page 17) is not needed, and the scripts check the tape (`print:`). The month name, the year and the `S M T W T F S`
  line of 10 print as graphics lines (BLDSPEC/ACA/SKPCOL, AVIEW) and are matched as `(graphics)`.

## Check status (`ul_41.py check calendars`)

Raw files current, all ten scripts pass, and the keyed compile agrees for all ten. The ROM-listing check
(`np-hp41-listing`) cannot be run as built for most of the book; limits of the check tools, not of the listings:

- Programs over about 310 bytes (02, 05, 07, 09, 10) do not import: `np-hp41-listing` (and the program-loader test, which
  imports every `raw:` before the script's SIZE) run the 41CV at its power-on memory, which holds about 310 bytes of
  program. The scripts for these five use `model: 41cx`, which imports them. The ROM listing of all ten was verified with
  a private copy of `tests/hp41_listing.c` that keys `SIZE 000` before the import: every line of all ten programs matches.
- 04 and 08: the tool types the label `M-DAY` / `G-C` on the keys, and in ALPHA the bare `-` key types `Q` (the 41's own
  layout; the hyphen is SHIFT then `-`), so GTO does not find the label and every line is shown one step late. With the
  first (step 00) line dropped all 98 and 93 lines match. The scripts type the hyphen as `shift -`.
- 03 needs `82143a.mod` for `PRA` (the ROM shows `XROM 29,08`); the script names the module.
