# Owner's Pac programs (HP-75 Owner's Manual)

- Scan: https://literature.hpcalc.org/community/hp75-om-en.pdf (item
  https://literature.hpcalc.org/items/1072), 364 PDF pages, 230,120,570 bytes,
  SHA-256 `72c2638583f36d9954f19b3296d290bf2c02b63321e239c6ca752b5567139379`.
- Title as printed: "HP-75 Owner's Manual", November 1982, 00075-90001 Rev. B.
- Book page N is PDF page N + 2. The listings are Appendix F, "Owner's Pac Program
  Listings" (book pages 308-319; PDF pages 310-321): the three prerecorded
  programs shipped with the HP-75, which the manual's sections 1, 11 and 14 use
  as its examples.

The listings are printed by an HP-75 printer; each was read from the scan by eye
and retyped (the scan's text layer is unusable for them). Every line's spacing was
then checked against the page image: each character cell the printer inks (spaces
inside quoted strings included) is inked in the transcription, and none else.
The HP-75 itself confirms the rest: each program is typed in, listed back with
`PLIST` and compared line for line, and a program with a typo would not run the
manual's example.

| NN | Title | File | Lines | Listing book pages (PDF) | Example book pages (PDF) | Verification |
|----|-------|------|-------|--------------------------|--------------------------|--------------|
| 01 | Money | MONEY | 74 | 309-310 (311-312) | 22-24 (24-26) | the savings example: $2000, 9 periods, 17/12 %, deposit $30 gives "Future amount: $2559.80" |
| 02 | Pay Attention | PAYATTN | 156 | 311-314 (313-316) | 170-171 (172-173) | the one-player easy game: prompts, "Here we go, AB.  Pay attention!", the hidden row with "AB:100", and the right arrow moving the bracket |
| 03 | Name List | NAMELIST | 128 | 315-319 (317-320) | 213-216 (215-218) | the telephone directory: William Tell, John and Helen Tell are entered and displayed as the book shows |

PAYATTN hides characters picked at random, so its example checks what does not
change from run to run: the prompts, the greeting, the starting score and the
cursor keys. NAMELIST keeps its entries in a data file named by the user (the
example uses `D`).

## Not as printed

None. The printer's `#` is the HP-75's not-equal sign, as in the other books, and
the manual's apostrophes in quoted strings are typed as `'`.

## Notes on the book

- **MONEY** names its variable `C0$` (letter C, digit zero); the printed zero and the
  letter O look alike, and the HP-75 refuses `CO$`.
- The manual's text for each program says the card recording is 2205 bytes (MONEY),
  4708 bytes (PAYATTN) and 2481 bytes (NAMELIST); the typed programs are about the
  same size once the HP-75 stores them.
