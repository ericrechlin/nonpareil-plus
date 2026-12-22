# HP-11C / 12C / 15C / 16C (Voyager) application books

Program Library entries from the books on the literature site at hpcalc.org (literature.hpcalc.org, which is
definitive). Each program is the listing **transcribed from the book's page**, keyed in on the emulated calculator by the
program loader, with the book's **worked examples as the test**. Nothing is constructed or remembered: every line is read
from the page.

| Book folder | Book | Programs |
|---|---|---|
| `hp11c-solutions` | HP-11C Solutions Handbook (00011-90009, April 1981) | every program with a listing |
| `hp12c-solutions` | HP-12C Solutions Handbook (00012-90009 Rev. F, July 1987) | every program with a listing; keystroke-only procedures are not programs |
| `hp12c-realestate` | HP-12C Real Estate Applications Handbook (00012-90015 Rev. B, March 1984) | every program with a listing |
| `hp12c-leasing` | HP-12C Leasing Applications Handbook (00012-90021, December 1982) | only two: book pages 54-55 and 93-94 |
| `hp15c-applications` | HP 15c Collector's Edition Advanced Functions Handbook (Edition 3, July 2023) | the programs in the "Application(s)" sections |
| `hp16c-ieee` | HP 16c Collector's Edition **Owner's** Handbook (Edition 2, November 2025), Appendix D | the two IEEE conversion programs |

In the Program Library the two Collector's Edition books are titled "HP-15C Advanced Functions
Handbook: Applications" and "HP-16C Owner's Handbook: IEEE Format Conversion (Appendix D)" (the books' own
printed titles, above, are unchanged, and neither the programs nor their order, files or listings changed).

item names an "HP 16c Collector's Edition Advanced Functions Handbook"; his site has no such book (the 16C has one
handbook), and the two IEEE programs are at the end of the Owner's Handbook, Appendix D, book pages 116-119. That is the book used.

The manuals are pinned (SHA-256) in `tools/fetch_pac_manuals.py`: `python3 tools/fetch_pac_manuals.py --voyager` puts them in
`pacs/manuals-voyager/` (not committed). The 15c and 16c PDFs are HP's own Collector's Edition files (the page text is exact);
the 11C and 12C PDFs are community scans, whose text layer is OCR with errors.

## Layout

```
<book>/README.md           the book: PDF file and SHA-256, title/part/edition as printed, one row per program
                           (book pages, PDF pages, steps, example, status), differences from the book, programs not shipped and why
<book>/NN Title.txt        the listing (loader format, below)
<book>/NN Title.script     the book's worked example(s) (script format, below); one script per program that has an example
```

`NN` is the program's position in the book's contents (two digits); `Title` is the title the book gives it. The Program
Library takes the book from `VOYAGER_BOOKS` in `tools/program_library.py` (already set for all six books; a book appears once it
has a `.txt`), the entry's page from the script's `source:` line, and its note from `# Note:` comments in the listing.

## The listing (`NN Title.txt`)

Format: `doc/native/program-loader.md` (the loader keys it in through the calculator's keyboard and reads every step back from
the calculator's own program display). Header, then one line per printed step:

```
model: 12c
title: Loan With a Constant Amount Paid Towards Principal
source: HP-12C Solutions Handbook (00012-90009 Rev. F), book pages 24-25 (PDF pages 29-30); https://literature.hpcalc.org/community/hp12c-sh-en.pdf (SHA-256 9a3ea0da...)
# Note: ...            (only to say how this listing differs from the book, or a printed error kept as printed)
00  ... (not listed: the 12C's step 00)
01  45 15
02  44 6
```

- `model:` is `11c`, `12c`, `15c` or `16c`. A 15C program that needs the 15C-192 memory is `15c-192` (say why in the README).
- The step number is the book's; the keycodes are what the book's **DISPLAY** column prints for that step (`43,22,B`, `44 40 1`,
  `45 15`, `42,21,11`), exactly as printed. Spaces or commas both parse. The keystroke (KEYSTROKES) column is the second copy of
  the same step: **the two columns must agree** (f LBL A is 42,21,11); a disagreement is a misread or a printed error: settle it by
  the page image and say so in a comment.
- Voyager keycodes are the row-column numbers (a digit key prints as the digit; `.1`, `.2` for the index after a decimal point; the 16C prints hex digits
  b and d in lower case, the loader accepts either case). The 12C and 10C show GTO operands as digits typed one by one, as printed.
- A step the page does not make clear is marked `# LOOK` and settled by the other column, the book's description or the example,
  with a comment saying how.
- Numbers are not programs' own lines on a Voyager: a number is keyed digit by digit, one step per digit, as the book prints it.
- One program per file; a program the book prints in parts (a main listing and a subroutine) is one listing if the book gives
  consecutive step numbers, otherwise one file per part, named in the README.

## The script (`NN Title.script`)

Format: `doc/native/program-loader.md` ("Keystroke scripts"). Each worked example of the book, key by key, with `=> text` checks of
the display the book prints (the loader's comparison ignores runs of spaces; digits compare exactly):

```
model: 12c
source: HP-12C Solutions Handbook, book page 25 (PDF page 30): Example 1
keys: f CLEAR FIN 360 n 12 i ... R/S => -402.31
```

- Run the example the book's way, including the mode settings it names (f 4, f 2, USER, DEG/RAD, f FIX n ...). Put the book's data
  in; check the book's printed results. `wait: s` for a program that PAUSEs; `#nn` presses a keycode (f-shifted legends the key
  map lacks, e.g. `f #49` is the 16C's EEX). Hold the source's page numbers in `source:`.
- If an example does not pass after the listing has been re-read against the image and is right, it is a **known difference**:
  the check expects what the calculator shows, a `#` comment gives the book's printed value and the likely cause (a printed
  value rounded or mistyped, as in `pacs/programs-hpcalc/README.md`), and the book's README lists it. Do not alter a listing to
  make an example pass.
- A program with no worked example has no script (the README says so); if the book gives formulas or a check, a script may test
  against them with the formula stated in `source:`.

## How a listing is checked

1. Read the page image (`python3 tools/voyager_books.py page <pdf> <pdf page>`; render at 110-150 dpi and LOOK at it)
   and transcribe. `python3 tools/voyager_books.py steps <pdf> <pdf pages>` proposes lines from the PDF's text layer, which
   on the 11C and 12C is OCR (`52` read as `62`, `43 35` as `4335`, `O` for `0`): a candidate, never the source. Every
   step number must run 01, 02 ... with no gap, to the last step the book prints.
2. `build/native-small/np-program-loader-test build/all-calculators pacs/programs-voyager/<book> tests/fixtures/programs`
   (CTest `voyager-<book>`) keys the listing in on the emulated calculator, reads every step back through its program
   display (a step that does not read back as written is refused), and runs the scripts.
3. Programs whose keystroke column and display column disagree, whose example fails, or whose step count does not equal the
   last printed step, are not shipped until settled; the README lists each.
