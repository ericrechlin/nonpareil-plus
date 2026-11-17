# HP-41 Users' Library Solutions: Lend/Lease/Savings

- Manual: `pacs/manuals-ul-41/hp41-ul-lendlease-en.pdf`
- SHA-256: `3810e00081fef86d62d0999a58bbebe5c4cafc120d0f49eb316617228b71e051`
- Title: HP-41 Users' Library Solutions: Lend/Lease/Savings (back cover: "Lending, Saving and Leasing").
  Part number and date as printed on the back cover: 00041-90086 Rev. C 11/80.
- Book page n is PDF page n + 6.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Constant Payment to Principal Loan | 1-6 | 109 | 008 | script (8% loan, schedule and accumulated interest) | ok |
| 02 | Rule of 78's | 8-12 | 46 | 005 | script | ok |
| 03 | Amortization Schedule | 13-20 | 127 (END printed without dots) | 009 | script (examples 1 and 2) | ok |
| 04 | Add-On to APR with Odd Days | 21-27 | 121 | 008 | script | ok; see "E6-" below |
| 05 | Savings Plan | 28-36 | 194 | 012 | script (41CX: over 340 bytes) | ok |
| 06 | Interest Conversions | 37-46 | 158 | 007 | script (examples 1-4; 41CX) | ok |
| 07 | Lease with Additional Payments in Advance | 47-53 | 141 (END printed without dots) | 008 | script | ok |
| 08 | Skipped Payments | 54-59 | 77 | 008 | script (E. PMT) | ok |
| 09 | Compounding Periods Different from Payment Periods | 60-67 | 187 | 008 | script (examples 1 and 2) | ok |
| 10 | Compound Interest Solutions | 68-76 | 431 | 010 | script (examples 1-4; 41CX) | ok |

All ten programs have a worked example, so none is formula-settled. The scripts set FIX 2 (the book's
displays are two-decimal) and USER mode where the book does; every example value matches the book.
`ul_41.py check lendlease` is clean (raw current, ROM listing, keyed compile, scripts).

## Notes on transcription

- Printer tape width is 11 characters per row; wrapped text lines were rejoined. Leading spaces inside a
  text step (05 steps 41 and 49, 08 step 19) were read from the glyph positions and the 15-character
  limit of one text step, and agree with where the tape wraps.
- 04 step 108 is printed ` E6-` (the 82143A tape elsewhere prints ` E-6`, as 07 step 126). The compiler
  accepts only ` E-6`, so the listing has ` E-6` with a comment; the ROM listing shows ` E-6` for it.
  This is a compiler gap, not a difference in the calculator's behaviour (the example passes).
- 06 and 10 reuse local labels 01-04 in different sections as printed; the calculator resolves them
  forward from the call, and the examples pass.
- 05 and 09 and others show the book's `<`/`>` in prompts as `<` `>`; the book's typeset example display
  shows parentheses.

## Script notes

- `alpha: TEXT` fills the ALPHA register without keying; the 05 example's "Y" answer is keyed as
  ALPHA, Y, ALPHA on three `keys:` lines (one line `ALPHA Y ALPHA` leaves ALPHA mode on in the script runner).

## Known differences and printed errors

None.
