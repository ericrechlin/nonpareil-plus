# HP-41 Users' Library Solutions: Real Estate

- Manual: `pacs/manuals-ul-41/hp41-ul-realestate-en.pdf`, SHA-256
  `45391978a0f602282ed0a4688a0eca618d0f244d56a9e7ab96377014d0689f00` (82 PDF pages, a scan; the text layer is OCR).
- Title as printed: "HEWLETT-PACKARD HP-41C USERS' LIBRARY SOLUTIONS Real Estate". Part number as printed on the back
  cover: 00041-90136 (no edition date found in the text layer).
- Contents: 10 programs. Book page n is PDF page n + 6. Entries 2 and 8 (and 10, Residential Analysis, listed on the
  contents continuation page) need one memory module in the book; the scripts use SIZE as printed.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Income Property Analysis | 1-5 | 176 | 016 | script (printer module, prompts only) | ok |
| 02 | Mortgage Yield | 7-12 | 219 | 017 | script | ok |
| 03 | Mortgage Pricing | 14-17 | 127 | 021 | script | ok |
| 04 | Amount of Equity at Any Time | 19-21 | 68 | 010 | script | ok |
| 05 | Wrap-Around Mortgage | 23-26 | 131 | 011 | script | ok |
| 06 | Internal Rate of Return | 28-31 | 82 | 014 | script (`wait: 120` for the iteration) | ok |
| 07 | Variable Analysis of Real Estate Investment | 32-36 | 208 | 015 | script | ok |
| 08 | Real Estate Investment Analysis for Property and Land | 38-43 | 199 | 023 | script (year 1 values) | ok |
| 09 | Ellwood Income Valuation for Income Property Appraisal | 44-47 | 112 | 009 | script | ok |
| 10 | Residential Analysis (Rent or Buy) | 49-54 | 161 | 014 | script (inputs and year 1 column of the book's table) | ok |

Every program is listed back by the ROM as printed and the keyed compile agrees; all scripts pass with the book's values.

## Notes

- 01 sets flag 21 (printer enable). The book's example assumes a printer, so the script plugs the 82143A (`module:`);
  the printed results go to the printer and only the prompts are checked on the display. Without a printer, each
  AVIEW halts and R/S continues.
- 02, 03, 04, 05, 07, 09 display via PROMPT; the script checks the last 12 characters of long lines.
- 08 and 10 set flag 21; without a printer the program halts at each AVIEW, so the script presses R/S (as the book does).
- 09: the book prints `COEF=0.11`; the program text is `"COEF."`, so the calculator shows `COEF.=0.11` (value agrees).
- Listing step 126 of 01, `"INF/AP RATE?"`: the tape wraps the text after `INF/AP`; the space is taken to stand at the wrap.
- Text steps whose line the tape wraps are written on one line (the wrap is the tape width, not part of the text).

## Known differences and printed errors

None found.
