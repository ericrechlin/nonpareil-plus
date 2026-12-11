# Finance (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-finance-en.pdf
  (item https://literature.hpcalc.org/items/1077), 76 PDF pages, 23,758,737 bytes,
  SHA-256 `e7c8d984c47689c7e9b04506e01f8265c7e2c357cd25bf11c046020af0d8252f`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Finance".
- Back cover: "00075-90071 Printed in U.S.A.", reorder no. 00075-13009; undated. Every
  listing reads "Revision 11/01/82" (BREAK, DEPR, LEASE, GEOMET, ARITH) or
  "revision 11/01/82" (GROWTH, NOTES, BONDS).
- Book page N is PDF page N + 6. Table of contents on PDF pages 5-6.
- Authors, as the table of contents names them: Tom Brundage and Bill Olsen, Real Estate
  Microcomputing Systems, Inc. (all eight programs).
- File names: the book never names a program's file (no RUN or LOAD instruction, no name
  on the back cover). The names come from a list of the disc's files, each matched to its
  program by content; DEPR and NOTES agree with the listings' first lines
  ("Depr - Depreciation", "Notes:").

The listings are printed by an HP-75 printer, 35 characters a line; each was
read from the scan by eye and its spacing counted cell by cell on the page image.
No disc copy was available to cross-check: the transcription rests on the scan,
the spacing check and the worked examples.

| NN | Title | File | Author | Lines | Listing book pages (PDF) | Example book pages (PDF) | Verification |
|----|-------|------|--------|-------|--------------------------|--------------------------|--------------|
| 01 | Breakeven Analysis | BREAK | Tom Brundage and Bill Olsen | 117 | 7-9 (13-15) | 3-4 (9-10) | sample problem: breakeven volume, then leverage at 4000 units |
| 02 | Securities Earnings | GROWTH | Tom Brundage and Bill Olsen | 133 | 16-19 (22-25) | 11-12 (17-18) | sample problem, every result in the table |
| 03 | Notes | NOTES | Tom Brundage and Bill Olsen | 61 | 24-25 (30-31) | 21 (27) | sample problem: discount amount and net cost |
| 04 | Bond Price and Yield | BONDS | Tom Brundage and Bill Olsen | 109 | 31-33 (37-39) | 27-28 (33-34) | sample problems 1 (price) and 2 (yield) |
| 05 | Depreciation Calculator | DEPR | Tom Brundage and Bill Olsen | 85 | 40-42 (46-48) | 36 (42) | sample problem: 200% declining balance with switchover, years 1-3 |
| 06 | Lease versus Purchase | LEASE | Tom Brundage and Bill Olsen | 157 | 50-53 (56-59) | 44-46 (50-52) | sample problem: all ten years and the final net advantage |
| 07 | Present Value of a Geometric Series | GEOMET | Tom Brundage and Bill Olsen | 81 | 58-59 (64-65) | 55 (61) | sample problem, then View of every value |
| 08 | Present Value of an Arithmetic Gradient Series | ARITH | Tom Brundage and Bill Olsen | 83 | 64-65 (70-71) | 61 (67) | sample problem, then View of every value |

Every example passes on the emulated HP-75: the book's results, displayed as
the programs show them.

## Not as printed

None.

## Notes on the book

- **Lease versus Purchase:** the solution table (PDF page 51) prints "Net advantage is
  1028.12" for year 6; that is the year-7 result, which the table repeats for year 7 on
  PDF page 52. The program displays 1241.47 for year 6, and the example checks that.
- **Breakeven Analysis, line 990:** `V(4)=V(5)+V(1)/(V(2)-V(3))` divides only the fixed
  costs by the margin, so the number of units is right only when the profits are zero (as
  in the book's example). As printed.
- **Rounding:** FNR in GROWTH (line 160), NOTES (line 140) and BONDS (line 250) adds
  `5/10^P` (not .5) before INT; the results the book shows come out right.
- **Bond Price and Yield, line 380:** an error in the settlement date goes to `GOSUB 1060`
  (the options menu), where every other input goes to `GOSUB 1010` ("Oops..."). As
  printed; the example does not reach it.
- **Securities Earnings:** the search for the number of years stops at 40 (`FOR N1=1 TO
  40`); in the sample the present value never reaches the price, so the program reports
  "Price 66 assumes 41 years" and the intrinsic value for N1=40, as the book shows. The
  problem statement says "current payment ratio" for the payout ratio.
- **Present Value of an Arithmetic Gradient Series:** the user instructions (PDF page 68)
  print "progarm" for "program".
- The solution tables write many displays loosely (case, spacing, punctuation), e.g.
  "$$ BREAKEVEN ANALYSIS $$" for "$$ Breakeven analysis $$", "Growth rate (decimal)?" for
  "Growth rate?", "Final PE ratio" for "Final P/E ratio", "Settlement date (mm,dd,yyyy)?"
  for "Settlement date(mm,dd,yyyy)?", "Switchover to SL (Y/N)?" for "Switchover to SL
  (Y/N)", "Loan interest rate (%)?" for "Loan interest rate? (%)", "Final net advantage:
  214.44" for "Final net advantage: $ 214.44", "Profits 0" for "Profits 0.00"; the
  examples match the programs' real displays.
- The printer's capital I often loses a dot of its top bar and then looks like the digit 1
  (BREAK prints `1F` for IF on lines 570 and 690). Every such glyph was read as I where the
  code needs a variable or keyword: GROWTH lines 540 (`I3#0`) and 810 (`I<5`; with `1<5`
  the example's present value is 59.14, not the book's 59.18), BONDS lines 540, 590 and
  950, NOTES line 370 (`F*I/100`), GEOMET line 440 (`I=G`, the same glyph as the I of
  its IF).
