# High-Level Math (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-highmath.pdf` (76 PDF pages; book page N is PDF page N+4)
- SHA-256: `eece0670a67f62778b3bffdf92b73b392ac3b6129d02e73448722e2d9fd49d9a`
- Title as printed: "Users' Library Solutions High-Level Math" (cover); "HIGH LEVEL MATH" (back cover)
- Part number and date as printed (back cover): "Reorder No. 00097-14011 Printed in U.S.A. 00097-90186 Rev. D 5-78"

Twelve programs in the table of contents (page ii); two of them are two-card
programs, so there are 14 listings.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|---|---|---|---|---|---|
| 01 | Eigenvalues for 3rd Order System | 1-5 (5-9) | 217 | 97 | example page 2, sample problems 1-3 (97 tape checked in MAN mode) |
| 02 | Eigenvalues/Vectors of 3rd Order Systems | 6-10 (10-14) | 221 | 97 | example page 7, sample problems 1-2; see note 1 |
| 03 | Matrix Algebra | 11-15 (15-19) | 191 | 97 | example page 12 (P*Q) |
| 04a | Characteristic Equation of a 4 x 4 Matrix (card 1) | 16-20 (20-24) | 187 | 97 | example page 17, both samples: r1-r3, then card 2 read while r3 flashes (`card:`): r4 = 2.00, -5.00; card 1 re-read for sample 2; see notes 2 and 3 |
| 04b | Characteristic Equation of a 4 x 4 Matrix (card 2) | 21 (25) | 47 | 97 | read by the 04a script at the MRG pause (`card:`, merged by the ROM): r4 of both samples |
| 05 | One Card Determinant and Inverse of a 5 x 5 Matrix | 22-26 (26-30) | 216 | 97 | example page 23 (det and the 25 inverse elements on the 97 tape) |
| 06a | Simultaneous Equations in Six Unknowns (card 1) | 27-32 (31-36) | 224 | 67 | example pages 28-29: c1-c5, A55, the solution r ... w (SCI 9); card 2/2 read by the book's missed-card steps 9-11, see note 6 |
| 06b | Simultaneous Equations in Six Unknowns (card 2) | 33-34 (37-38) | 166 | 67 | read by the 06a script (`card:`, both sides, merged by the ROM after g MERGE) |
| 07 | Roots of Polynomials | 35-43 (39-47) | 208 | 67 | examples pages 36-39 (both examples, reduced coefficients included) |
| 08 | Miscellaneous Special Functions A | 44-49 (48-53) | 220 | 97 | example page 46, sample problems 1-8; the data card (S1-S9) is keyed in from pages 44-45 |
| 09 | Miscellaneous Special Functions B | 50-54 (54-58) | 223 | 97 | example page 51, sample problems 1-7 |
| 10 | Incomplete Gamma Function | 55-58 (59-62) | 79 | 97 | example page 56 (four values, SCI 9) |
| 11 | Incomplete Beta Function | 59-62 (63-66) | 105 | 97 | examples page 60 (four values, SCI 9) |
| 12 | Incomplete Elliptic Integrals | 63-67 (67-71) | 155 | 67 | example page 64, sample problems 1-2 |

## Notes

1. **02**: the book's exact 0 in eigenvector v3 prints on the 97 as
   `1.000000000-09 ***` (a residue too small for FIX 4, so the printer
   switches to scientific notation). The 97 script's print line holds what the
   97 prints, with a comment; the book's value is 0. The program also prints the
   eigenvalue the book labels lambda3 (-3) before lambda2 (-1).
2. **04a, printed errors**: step 130 reads `RCLA 36 11` and step 152 reads
   `RCLB 36 12` (both columns agree), where the formula on page 16 needs RCL 5
   (a6) and RCL C (a13). As printed, r3 is wrong for a general matrix; the
   book's examples have a6 = a11 = a16 = 0 and still pass. The steps are kept as
   printed, with comments.
3. **04a, data entry**: the book keys the 16 elements during the program's
   pauses after A. The loader paces its keys too slowly to land inside those
   pauses, so the scripts store the values where steps 038-052 put them (a1-a10
   in S0-S9, a11-a15 in A-E, a16 in I) and start at step 053 (`GTO . 053`).
4. **97 printer mode**: the book says NORM; the 97 scripts set MAN
   (`switch: 1 0`) so the tape holds only the program's own output.
5. **KEY ENTRY spellings**: the 67-form listings (06a, 06b, 07, 12) use the
   book's own key names (`h X:I`, `g MERGE`, `h PAUSE`, `g R→P`, `f R←P`,
   `GTOfa`, `E↑` ...), kept as printed with a comment on each step.
   In 06a, step 092 recalls B (`34 12`), in the sequence D, C, B, A.
   The preceding `34 01` at step 091 supplies the multiplier from R1.
6. **Two-card programs**: 04 and 06 read their second card with MRG (MERGE),
   which keeps card 1's steps; card 2 calls card 1's labels. The scripts read
   card 2 with `card:` (a second calculator writes it, this one reads it, and
   its ROM merges it). 04 reads it in the MRG/PSE loop while r3 flashes, as the
   book says. 06 has a single 1-s PAUSE after g MERGE, which a `keys:` line
   cannot catch (it ends when the display has been steady 1.5 s; a card read
   after the stop loads card 2 as a new program and the run ends in Error), so
   its script uses the book's own steps for a missed card (page 30, steps
   9-11: g MERGE, read card 2/2, R/S). The `# Note:` lines of 04a/04b and
   06a/06b say which card is read when.

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 7, 02 p. 12, 03 p. 17, 04a p. 22, 05 p. 28, 06a p. 34, 07 p. 45,
08 p. 51, 09 p. 56, 10 p. 61, 11 p. 65, 12 p. 69. Programs 05, 07, 09-12 are hand-lettered.

- 04b and 06b have no drawing of their own: the book draws one card for each of the pairs (04 "CARD I",
  06 "CARD 1/2"). Their blocks use the book's program title, cite the page of the drawn card and label no key.
- Programs 01 and 02 draw no title; the book's program title is used.
- LOOK cells: 06a ("RCL (for card 2/2)" is printed outside the card, under the first two keys, and is not in
  any cell); 12 (the first n label, "F(α,k')": the α could be an x).
- Every program except 04b and 06b has a drawing.
