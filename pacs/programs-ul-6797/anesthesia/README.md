# Anesthesia (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-anesthesia.pdf`, 68 PDF pages,
  SHA-256 `4f53a6251b76d0fdc42913e70093814628cf1e5596766434a9360ebb07d76bd7`.
- Title as printed (cover): "HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions / Anesthesia".
- Back cover: "Reorder No. 00097-14019 Printed in U.S.A. 00097-90194".
- Date: none printed on the cover, back cover or front matter.
- Book page N is PDF page N + 4. Table of contents on PDF page 4 (book page ii).

Fourteen programs, plus "Vapor Pressure Program Comments" (book page 26, not a
program) before 06-14. Every listing is a printed HP-97 tape on a "97 Program
Listing" form; the scripts are hand-written for each model (FIX and P⇄S keys
differ, `print:` lines are on the 97 only, and the 67's PRINTx pause needs `wait:`).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Anesthesia Parameters I | 1-5 (5-9) | 203 | 97 | sample problems 1-5, page 2 (97 also checks the printed tape) |
| 02 | Anesthesia Parameters II | 6-9 (10-13) | 112 | 97 | sample problems 1-5, page 7; data card keyed from the register table, page 9 (97 also checks the tape) |
| 03 | Pulmonary Medicine: Respiratory Set Up and Deadspace Adjustments | 10-15 (14-19) | 224 | 97 | sample problems 1-2, page 12 (97 also checks the tape) |
| 04 | Copper Kettle Anesthetic Regulation | 16-20 (20-24) | 186 | 97 | sample problem, page 17 (97 also checks the tape) |
| 05 | Anesthesia: Antoine Values from Experimental Data | 21-25 (25-29) | 183 | 97 | sample problems 1-2, page 22 |
| 06 | Anesthesia: Vapor Pressure of Water | 27-30 (31-34) | 92 | 97 | sample problems 1-5, page 28 (registers keyed from page 30) |
| 07 | Anesthesia: Vapor Pressure of Halothane | 31-34 (35-38) | 92 | 97 | sample problems 1-5, page 32 (registers from page 34) |
| 08 | Anesthesia: Vapor Pressure of Diethyl Ether | 35-38 (39-42) | 92 | 97 | sample problems 1-5, page 36 (registers from page 38) |
| 09 | Anesthesia: Vapor Pressure of Methoxyflurane | 39-42 (43-46) | 92 | 97 | sample problems 1-5, page 40 (registers from page 42) |
| 10 | Anesthesia: Vapor Pressure of Enflurane | 43-46 (47-50) | 92 | 97 | sample problems 1-5, page 44 (registers from page 46) |
| 11 | Anesthesia: Vapor Pressure of Fluroxene | 47-50 (51-54) | 92 | 97 | sample problems 1-5, page 48 (registers from page 50) |
| 12 | Anesthesia: Vapor Pressure of Cyclopropane | 51-54 (55-58) | 51 | 97 | sample problems 1-4, page 52 (registers from page 54) |
| 13 | Anesthesia: Vapor Pressure of Trichlorethylene | 55-58 (59-62) | 92 | 97 | sample problems 1-5, page 56 (registers from page 58) |
| 14 | Anesthesia: Vapor Pressure of Ethyl Chloride | 59-62 (63-66) | 92 | 97 | sample problems 1-5, page 60 (registers from page 62) |

## Notes

- Data cards. 02 and 06-14 read their constants from a data card; the scripts
  key the registers from the book's register table or register-contents tape.
- 01, 03: SET STATUS is FIX 0 (keyed first); FIX 0 shows a trailing point, so the
  book's "5556" is `5556.`. In 01 (4) the delivered concentrations 1.4 and 1.2 are
  printed in DSP 1, then the program sets DSP 0 and the display shows `1.`; the
  surgical deficit in (2) is only a PSE.
- 02: SET STATUS FIX 1. The R4 constant on page 9 is 133947.2137; its last digit
  sits under the cell border and is settled by example 4 (22.72 needs C = 213.7).
  C sets DSP 2 below 1 %, which stays set (the book's "20" in (4) shows `20.00`).
  The B and f C tables run until R/S: the scripts halt them with `stop:` and check
  the book's rows on the tape (the 97 prints one more value, 60.0, before halting;
  the book's list ends at 0.06). The halted display is not checked. The table loop
  alternates DSP 1 and DSP 2, so where R/S lands decides the mode; the scripts key
  DSP 2 before (5), as the book's 2.99 and 154.62 show.
- 03: labels 0-4 occur twice; a GTO finds the next one below it, as printed.
- 04, 06-11, 13, 14: the % correction is too small for FIX 2, so the display goes
  scientific, matching the book's `7.710629327-05` etc.
- 05: the book labels the result of (2) "T(C)"; it is Pv (mm Hg).
- 06-14 are one program with different constants (page 26); 12 (cyclopropane) is
  its first 50 steps followed by R/S (51 steps; page 26 calls it "identical with
  the first 51 steps").
- 10: step 083 is printed "• ÷" (a stray mark); the code is -24.
- 13: the title follows the table of contents ("Trichlorethylene"); Program
  Description I and the card read "Trichloroethylene".

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 7, 12, 17, 22, 27, 33, 37, 41, 45, 49, 53, 57, 61, 65; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 14 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 01: the second label may read T→ R/S (the R is a small raised letter over "/s"); a stray mark sits
- 02: hand lettering: the subscript of F_{D} and the "%c" are the least clear.
- 05: three lines are drawn over the first key (INT., T(°C)↑P_{V}, Σ+).
- 06: the title is typed "VAPOR PRESS ORE OF WATER" (a gap inside PRESSURE).
- 12: the P of PROPANE in the title is drawn raised. ENTER P_A, drawn over ALT → P_A, is the gold f B: the
  User Instructions key it so (step 3'), although the program as printed has no LBL b.
