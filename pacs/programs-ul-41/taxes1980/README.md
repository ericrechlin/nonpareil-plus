# HP-41 Users' Library Solutions: 1980 Taxes

- Manual: `pacs/manuals-ul-41/hp41-ul-taxes1980-en.pdf`, SHA-256
  `815934ff997aac4a028b2ff23500a0e77c2e5d52836c054ba00f791c54f3bc6e` (112 PDF pages, a scan; the text layer is OCR).
- Title as printed: "HEWLETT-PACKARD HP-41C USERS' LIBRARY SOLUTIONS 1980 Taxes" (program written by Mike Carlson,
  copyright 1980 Anthony A. Vertuno).
- Part number as printed (back cover): 00041-90338. No date is printed.
- Contents: 13 items, 15 programs (entry 7 holds four rate schedules). Entry 1, "1040 Calculation" (book pages 1-10, PDF 5-14),
  is the overall run-through and the worked example, which is covered by the 02 TX and 04 F1 scripts. Book page = PDF page - 4.
- PDF pages 84-110 (a second "Table of Contents" and "Bar Codes 1980 Taxes") are magnetic-card bar codes, not tape
  listings; they are not transcribed. The book's contents lists the rate schedules as SX, SY, SYS, SZ.

| NN | Program | Book pages (PDF) | Steps | SIZE | Verified by | Status |
|----|---------|------------------|-------|------|-------------|--------|
| 02 | TX, Income Tax Control Program | 11-13 (15-17) | 65 | varies, 25+ (026 in the example) | worked example (shared with FT) | ok |
| 03 | FT, Income Tax Calculation Program 1 | 14-17 (18-21) | 87 | 025 (026 in the example) | worked example (02 script) | ok |
| 04 | F1, Income Tax Calculation Program 2 | 18-22 (22-26) | 106 | 023 | worked example, with SY | ok |
| 05 | SD, Schedule D, Capital Gains | 23-27 (27-31) | 108 | 049 | worked example | ok, label differences |
| 06 | SA, Schedule A, Itemized Deductions | 28-35 (32-39) | 116 | 042 | worked example | ok |
| 07a | SX, Rate Schedule X (single) | 36-38 (40-42) | 82 | 004 | value from the Schedule G example | ok |
| 07b | SY, Rate Schedule Y (married, joint) | 36-37, 39 (40-41, 43) | 80 | 004 | values from the MAXTAX example and Form 4726; F1 example | ok |
| 07c | SYS, Rate Schedule Y (married, separate) | 36-37, 40 (40-41, 44) | 80 | 004 | no worked example; listing readback only | ok |
| 07d | SZ, Rate Schedule Z (head of household) | 36-37, 41 (40-41, 45) | 80 | 004 | no worked example; listing readback only | ok |
| 08 | SG, Schedule G, Income Averaging | 43-49 (47-53) | 55 | 005 (printed; see below) | worked example | ok, label differences |
| 09 | MAXTAX, Maximum Tax on Personal Service Income | 50-55 (54-59) | 108 | 049 | worked example | ok, one known difference |
| 10 | AMINTX, Alternative Minimum Tax and Minimum Tax | 56-63 (60-67) | 116 | 050 | worked example | ok, one known difference |
| 11 | AM1, Adjusted Itemized Deductions | 64-66 (68-70) | 36 | 042 | used in the MAXTAX and AMINTX examples | ok |
| 12 | ITCJOB, Investment Tax Credit and Jobs Credit | 67-73 (71-77) | 120 | 002 | worked example | ok, one known difference |
| 13 | PYRLTX, Payroll Tax Program | 74-78 (78-82) | 149 | 006 | worked example (married table) | ok |

## Notes on the listings

- The listings of 03 FT, 05 SD, 06 SA, 11 AM1 and 12 ITCJOB end in `.END.`; the others print `END`; both are written as printed.
- The rate-table constants are encoded in the programs themselves (step arguments such as `1.422123244`
  and the bracket widths in $100). They are transcribed from 220-250 dpi renders; wrapped numbers are one step.
- The book prints no rate tables. SX, SY and PYRLTX's married table are confirmed by the book's own worked results. SYS and SZ have
  no worked example in the book, and no other primary source is used for them: they are checked only by the ROM listing readback and
  the keyed compile (the transcription), with no script. (A formula check from the IRS schedules was dropped: those tables would not
  come from this book.)
  PYRLTX's single table (steps 73-91) is not exercised by the book's example (married only) and has no other check.
- Text of two or more words that wraps on the tape (`"JOBS CR` / `? KEY J"`) is one string; a wrapped line ends where the tape
  breaks and the space at the break is part of the text.
- 04 F1 keys the registers FT leaves directly (the book clears FT and loads F1 and SY mid-example); 06 SA, 09, 10 likewise store the
  registers the earlier runs leave (AGI and so on), because a script cannot clear and reload program memory.
- 02 TX: SIZE 026, as the book's example. The book's PRINT-mode `[R/S]*` presses are all pressed (no printer).

## Printed errors / known differences

- 08 SG: the book says SIZE 005 (instructions and register sheet), but SG's `STO 07` and TX's `ISG 07` need register 07 (SIZE 008 or more);
  at SIZE 005 the 41 shows NONEXISTENT. The script keys SIZE 025.
- 09 MAXTAX, example: the book prints `MAX TAX=49,820.20`; Form 4726 line 17 and the next display (`LO TAX=49,842.20`) say 49,842.20, which is what the
  41 shows (known difference: printed digit error). The example text also says to load "SX", but its displays are married-joint (YTAX), so SY is loaded.
  Step 03 prints `CF 13` (other programs `CF 12`); transcribed as printed (flag 13 is unused).
- 10 AMINTX, example: the last `[R/S]` is printed as `LOAD F4`; that prompt appears only when AMINTX was called from F1 (flag 06 set).
  Run alone the program stops at step 115 with `12,127.00` in X (known difference). The book's "TX" requirement is real: AMINTX uses TX's `Y` routine.
- 12 ITCJOB, example: the book prints `L2<c>=200.00` after keying 250 for the first-year wages; the 41 shows `250.00`, the 250 on line 2 of Form 5884
  (known difference: the 200 belongs to line 7). Also printed as `L3=300` (the 41 shows `300.00` in FIX 2).
- Example labels that differ from the listings (not numeric): 05 SD `ALT MIN TX?` / `SCHED D INC=` (listing: `ALT MIN TAX?`, `SCH D INC=`);
  08 SG `LINE 13:` / `LOTAX=` (listing: `LINE13`, `LO TAX=`); 12 ITCJOB `ITC+JOBS=` (listing: `ITC+JOBS CR=`), `1 YR. WAGES?` (listing: `1 YR. WAGES ?`).
  The scripts expect what the 41 shows.
- Display note: the 41 shows 12 character cells; for longer lines the scripts expect the tail the emulator shows.
