# HP 16c Collector's Edition Owner's Handbook: IEEE Format Conversion (Appendix D)

157 asks for "the two IEEE conversion programs at the end of the HP 16c Collector's Edition Advanced Functions
Handbook". the literature site at hpcalc.org has no such book: the 16C's handbook is the Owner's Handbook, and the two programs are its
Appendix D, "Programs for Format Conversion", book pages 116-119. That book is used.

- Manual: `pacs/manuals-voyager/hp16c-ce-oh-en.pdf` (https://literature.hpcalc.org/official/hp16c-ce-oh-en.pdf), SHA-256
  `51d32ee22863d07c80c21ad8b7599287baf4822ca9f6be5138d5b85fb1ad0780`. HP's own PDF: the text layer is exact, and the page images
  were compared with it (PDF pages 120, 121 and 123 viewed; every step number and code equals the image). Book page n is PDF page n + 4.
- Title page: HP 16c Collector's Edition, Edition 2, November 2025. No HP part number is printed.

| NN | Program | Book pages | Steps | Example | Status |
|----|---------|-----------|-------|---------|--------|
| 01 | Conversion from IEEE Format to HP 16c Format (GSB B) | 116-118 | 65 | page 117: four conversions (-0, +infinity, 2^-126, 1 + 2^-23); the last line, `f CLEAR PREFIX` showing `1000000119`, is not keyed (the PREFIX display lasts only while the key is held) | ok |
| 02 | Conversion from HP 16c Format to IEEE Format (GSB A) | 118-119 | 74 | page 119: 8 x 10^72 (overflows to +infinity), 1.404 x 10^-45, pi | ok |

Notes:
- The book prints the hex digit keys B and D as `b` and `d` in the Display column (`001-43,22, b`); the listings keep that.
- The examples' "STATUS: 2-32-0000" (2's complement, word size 32, no flags) is set by keying `DEC 32 f WSIZE` first.
- `f EEX` in the examples: the 16C's EEX is the gold legend of the CHS key (`f #49`).
- The program-loader change that came with this book: it accepts the 16C's lower-case hex digits `b` and `d` and compares hex digits
  in either case.
