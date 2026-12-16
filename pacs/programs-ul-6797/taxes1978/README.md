# 1978 Taxes (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-taxes1978.pdf`, 76 PDF pages,
  SHA-256 `10b32222bc0fc6889d3108c9b69743490e7c55de00e3f77299ae652552a7728e`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / 1978 Taxes".
- Back cover: "Reorder No. 00097-14004 Printed in U.S.A. 00097-90179" (no date printed).
- Book page N is PDF page N + 6. Table of contents on PDF page 4.
- Tax law: 1977 returns (the introduction says the tables and calculations apply equally to 1978
  returns). It is long obsolete; the programs are transcribed as printed.

Every listing is a transcription of the printed form, read from the scan; the KEY CODE column
decides what is keyed in. Programs 8 and 9 are HP-67 listings (their forms carry HP-67 codes,
every tenth step number printed); the rest are HP-97 listings.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Income Tax Planning - I | 1-8 (7-14) | 205 | 97 | sample problem, page 3 (three taxes), tax table card 2 married-joint written to and read from an emulated data card |
| 02 | Federal Income Tax - Single, Tax Table A | 9-13 (15-19) | 186 | 97 | sample problem, page 10 (cases a-f; f is out of limits) |
| 03 | Federal Income Tax - Joint or Separate, Tax Tables B and C | 14-18 (20-24) | 215 | 97 | FAILING: sample problem, page 15: joint case d prints 7,926.00, the program gives 7,924.00 (printed error, see notes); the other 30 values pass |
| 04 | Federal Income Tax - Single (Unmarried) Taxpayers (Schedule X) | 19-24 (25-30) | 218 | 97 | FAILING: sample problem, page 21: case a prints 113.34, the program and Schedule X give 113.35 (printed error); the other 22 values pass |
| 05 | Federal Income Tax - Joint or Separate (Schedule Y) | 25-30 (31-36) | 223 | 97 | sample problem, page 27 (twelve cases) |
| 06 | Schedule TC Tax Computation Schedule Form 1040 | 31-35 (37-41) | 140 | 97 | sample problem, page 32 (single and married filing separately; the 97 prints every line, the 67 script checks line 11) |
| 07 | Tax Deduction Schedule A Form 1040 Medical and Dental | 36-40 (42-46) | 92 | 97 | sample problems 1 and 2, pages 37-38 (the 97 prints the ten lines; the 67 script checks the last display) |
| 08 | Maxtax, Mintax, Alternative Tax - Joint Returns | 41-45 (47-51) | 219 | 67 | sample problem, page 42 (line 4, line 11, total tax) |
| 09 | Income Averaging Schedule G - Married | 46-50 (52-56) | 165 | 67 | sample problems 1-5, page 47 (problem 1 Error, then the final tax or line 25) |
| 10 | Federal Estate/Gift Tax - 1977 and Later | 51-55 (57-61) | 224 | 97 | sample problem, page 52 (ten transfers, tax and top rate) |
| 11 | Federal Estate Tax Credit for State Taxes Paid | 56-60 (62-66) | 159 | 97 | sample problem, page 57 (seven estates, credit and rate) |
| 12 | Estate/Gift Tax Portfolio Valuation | 61-65 (67-71) | 110 | 97 | PARTIAL: sample problem, page 63: quotes and valuation prices (read from R8) pass; the share counts cannot be keyed in the program's pause, so the values and total are not reached (see notes) |

## Notes

- The file names use "-" for the "/" of the book titles (Estate-Gift).
- 01 reads its tax tables from
  data cards (six printed on page 5, recorded as `# Data card` lines). The script writes card 2
  of the married-joint table (the registers keyed in, then W/DATA, two sides) and reads it back
  at the card prompt. The book's solution lists line 34 100,000; the program takes OTI, the
  sample's 90,300 (100,000 less two exemptions, 3,200 and half the capital gains), as the data
  entry. The three taxes are the book's printed regular, alternative and averaged values
  (page 3), read at 300 dpi: 42360.00, 41860.00, 40529.00 (R↓ steps back through them).
  Step 106's label table prints "E 102" while the listing has LBL E at step 106; the listing is kept.
- 03: printed error: the joint case d (taxable income 37,528, 5 exemptions) is printed
  7,926.00; the program gives 7,924.00; kept as printed, failing. Step 071's code reads 21 06 on
  the scan (faint); KEY ENTRY *LBL 0 and the GTO 0 steps settle 21 00.
- 04: printed error: case a is printed 113.34; Schedule X (page 20) gives 70 + 15% of
  (2,989 - 2,700) = 113.35, which the program shows. Kept as printed, failing. Step 076's key
  entry was settled as x>y? (16 -34), the only choice that makes the other 22 values pass.
- 02 and 03: the first output of each case is the tape's 750.00 (a zero-bracket constant the
  program stops on, shown 750. in DSP 0); out of limits shows all nines (9.999999999 99).
- 06 and 07 on the 67: the 67 shows each PRINTx in a pause of about 5 s, so the 67 scripts wait.
- 07: the form has only Listing I (92 steps) and no SET STATUS block.
- 08: two key-entry/code conflicts on the form: step 118 reads "SF 1" and 130 reads "SF 0" but
  both are printed with the codes 33 51 01 and 33 51 00 (STO - 1, STO - 0), and the program (the
  bracket taken off R1 and R0) only works with those codes; the codes are kept as printed.
  Step 132 prints "x>0" with code 31 82 (%); the code is kept (the tax step adds bracket x
  rate %). Every comment is on the step.
- 09: step 132's code is printed 31 82 (the % code) for the entry x>0; 31 81 was keyed, matching
  program 8 step 135, where RCL 0 is followed by the sign test and RTN. Sample problem 1 gives
  Error (a negative line 11), as the book says.
- 12: the form lists LBL C twice (steps 103 and 107), as printed. A flashing price is
  followed by a PSE of about 1 s; the user keys the number of shares in that pause. Here a key
  ends the pause, and the harness presses keys one at a time, so a multi-digit count cannot
  be keyed: the script uses one share and checks the prices (R8: 6.00, 7.08, 13.60 in FIX 2;
  the book's 6.00000, 7.08333, 13.60417). The values 600.00, 2,125.00, 6,802.08 and the total
  9,527.08 are not checked.

## Label cards

`labels.cards` holds the hand-label card drawn on each program's User Instructions page (format:
`../README.md`, "The label card"). Drawing pages (PDF): 01 p10, 02 p17, 03 p22, 04 p28, 05 p34, 06 p39,
07 p45, 08 p49, 09 p54, 10 p59, 11 p64, 12 p70. Every program draws a card.

- 01 draws a second card (p11, "TAX TABLE CARD 1 (or 2)": three dollar-range lines, no labels); 12 draws a
  second card (p69, "KEYSTROKE SEQUENCE FOR SAMPLE PROBLEM", no labels). The card with the labels is
  transcribed in each case (p10 and p70).
- 02, 03, 08: two-line titles are joined. 05: three-line names are joined.
- 08: only A is labelled. 09: "Married Taxpayers" over A-B and "Tax Only" over C-D are comments in the block;
  Joint/Separate are put in the f row over A to D.
- No LOOK cells.
