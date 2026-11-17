# HP-41 Users' Library Solutions: 1981 Taxes

- Manual: `pacs/manuals-ul-41/hp41-ul-taxes1981-en.pdf`, SHA-256
  `bde54e452189a97ad3a5b611aa3171d50305bf8122159dbbeb7ec0240e48994d` (132 PDF pages, a scan; the text layer is OCR).
- Title as printed: "HEWLETT-PACKARD HP-41C USERS' LIBRARY SOLUTIONS 1981 TAXES" (Individual Income Tax Program Package).
- Part number and date as printed (back cover): 00041-90403 Rev. A; no month printed.
- 14 programs. Book page = PDF page - 4. Bar-code pages (PDF 107-130) are not programs.
- The rate tables are the packed digit constants printed in the listings of "TR" (steps 25-37, 47-62, 111-125) and "MAX"/"AMX"
  (steps 128-152); they are transcribed as printed and exercised by the examples (the TR, P2, DT, MAX and AMX examples agree with the book).

| NN | Program | Book pages (PDF) | Steps | SIZE | Verified by | Status |
|----|---------|------------------|-------|------|-------------|--------|
| 01 | TX, Control Program | 8-11 (12-15) | 93 | - | used by every example | ok |
| 02 | TR, Federal Tax Rate Schedules | 12-17 (16-21) | 148 | 009 | worked example | ok |
| 03 | FT, Form 1040 page 1 | 18-24 (22-28) | 71 | 021 | worked example | ok |
| 04 | P2, Form 1040 page 2 | 25-35 (29-39) | 115 | 028 | worked example | ok, label difference |
| 05 | TT, Tax Table Adjustment | 36-38 (40-42) | 38 | - | exercised by the P2 example (TAX TABLE, TAX=4,193.00); no example of its own, listing readback | ok |
| 06 | SA, Schedule A | 39-48 (43-52) | 143 | 045 | worked example | ok |
| 07 | SG, Schedule G | 49-56 (53-60) | 75 | 009 | worked example | ok, one known difference |
| 08 | SD, Schedule D | 57-62 (61-66) | 85 | 048 | worked example | ok |
| 09 | DL, Schedule D Part V | 63-66 (67-70) | 64 | 048 | worked example (with SD) | ok |
| 10 | DT, Alternative tax from Schedule D | 68-74 (72-78) | 90 | 051 | worked example | ok |
| 11 | MAX, Maximum Tax | 76-84 (80-88) | 155 | 055 | the AMX example (book: "see the example for AMX"); 41cx model (371 bytes) | ok |
| 12 | AMX, Alternative Maximum Tax | 85-88 (89-92) | 71 | 055 | worked example | ok |
| 13 | MIN, Minimum Tax | 90-93 (94-97) | 44 | 053 | worked example | ok |
| 14 | AMN, Alternative Minimum Tax | 95-101 (99-105) | 152 | 053 | worked example; 41cx model (341 bytes) | ok |

Examples that need several programs load them together with `raw:` after keying SIZE. Listings with no printed END are not present;
the printed `.END.` / `END` is kept as printed (MAX/AMX/AMN listings end `.END.`, "TX" and "AMX" print `END`).

## Known differences and printed discrepancies

- SG (page 51): the book prints GTAX=10,822. and LO TX=10,822; the listing as printed gives L19,20=7,028, L21=6,030, L22=998, L23=3,992,
  L27=11,020, 1.25%=138 and GTAX=10,882 (the displayed lines are self-consistent). Treated as a transposed-digit misprint in the book;
  the script expects the calculator's 10,882. It is not settled further, since no other example exercises SG.
- P2 (page 27): the book prints the label `EXEMPS=`; the listing (step 30) is "EXMPS", so the calculator shows `EXMPS=7,000.00`.
  The example also relies on 7 exemptions already being in register 09 from the page 1 example; the script stores them.
  AMN (page 97) has the same EXEMPS/"EXMPS" label difference.
- SA (page 41): the example prints `MRTG:`; the listing (step 87) is "MORTG".
- DL (page 64): the book prints `SD INC=-3,000` without the decimal point; the calculator shows `-3,000.`
- SD (page 58) says "set flags 03 and 04" but shows every display; the script leaves them clear. In the TR-based examples the book
  shows a `TXABLE:` stop (printer flag 21 set); with flag 21 clear there is none.
- FT (page 19): the book keys `427,5` for the interest; 427.5 is what gives I+D=990.00.
- Long displays are checked as their last 12 characters.

## Notes on transcription

- Text lines that the tape wraps: the leading spaces were measured from the scan (e.g. P2 `"  1040 P2"`, SA/SG/SD `"  SCHED A"`,
  MAX/MIN `"  MAX TAX"`, TX `" INCOME TAX"`, TT `" TAX TABLE"`, DT `" SCH D TAX"`).
- No program here is formula-settled; programs without an example of their own (TT, MAX) are exercised through another program's book example.
