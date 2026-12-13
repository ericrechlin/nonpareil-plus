# Medical Practitioner (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-medical.pdf`, 72 PDF pages,
  SHA-256 `bd9588eee55eec8895733364d5a3ec2d7e201f016ae35926273a517927acb0c3`.
- Title as printed (cover): "HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions / Medical Practitioner".
- Back cover: "Reorder No. 00097-14005 Printed in U.S.A. 00097-90180", "Revision C 4-79".
- Book page N is PDF page N + 6. Table of contents on PDF pages 4-5.

Thirteen programs, all transcribed. Twelve listings are printed HP-97 tapes (02's form is headed "67
Program Listing I" but carries HP-97 codes); 04 and 12 are typed HP-67 listings. Every program has a
worked example and every example passes on both models with the book's values.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Blood Pressure Averages and Mean Arterial Pressure | 1-4 (7-10) | 55 | 97 | sample problem, page 2 |
| 02 | Pacemaker Rate and Interval Averager | 5-8 (11-14) | 79 | 97 | sample problem cases 1-3, page 6 (97 also checks the printed tape) |
| 03 | Blood Alcohol | 9-12 (15-18) | 73 | 97 | solutions 1-3, page 10 |
| 04 | Human Post-Trauma Epilepsy Seizure Prediction | 13-17 (19-23) | 113 | 67 | solution, page 14 |
| 05 | Bedside Blood-Gas Interpreter | 18-22 (24-28) | 153 | 97 | solutions A-D, page 19 (97 also checks the printed tape) |
| 06 | Body Density, Fat and Lean Mass from Skinfolds | 23-27 (29-33) | 139 | 97 | solutions 1-2, page 24 |
| 07 | Estimating Obesity, Body Fat Surface Area & Total Body Water | 28-32 (34-38) | 200 | 97 | solutions 1-4, page 29 |
| 08 | Fluid & Electrolytes/Body Burn Area | 33-36 (39-42) | 98 | 97 | solutions 1-3, page 34 |
| 09 | Fluid & Electrolytes/Potassium Balance (Scribner) | 37-41 (43-47) | 167 | 97 | solution, page 38 (non-print and print runs) |
| 10 | Anesthesiology Parameters | 42-46 (48-52) | 203 | 97 | sample problems 1-5, page 43 (97 also checks the printed tape) |
| 11 | Discounted Cash Flow Analysis - Net Present Value | 47-52 (53-58) | 74 | 97 | examples 1-2, pages 49-50 |
| 12 | Income Property Analysis | 53-57 (59-63) | 153 | 67 | sample solution years 1-5, page 54 (97 also checks the printed amounts) |
| 13 | Income Tax Planning - I | 58-64 (64-70) | 205 | 97 | sample problem, page 60, with tax table card 2 (married-joint) keyed in from page 62 |

Files: `/` in a title is `-` in the file name (08, 09).

## Notes

- 02: step 041 is printed "RCL D" with KEY CODE 21 14 (LBL D); it is keyed RCL D (36 14): the interval's
  standard deviation is s x 60000 (RCL D), as the mean's at 037-038. The typed KEY ENTRY spells
  multiply "x", zero "Ø" and R↓ "R" (KEY CODE -31): written ×, 0, R↓.
- 04: two steps carry LBL f b (015 and 019): f b clears print mode, f b again sets it (a `# Note:`).
  Step 113 (R/S) is on the "97 Program Listing II" tape (page 17), which also lists optional extra
  print steps for the HP-97 (not part of the listing).
- 05: the solution keys "195↑ 64 A", but the patient weighs 195 pounds and pounds are keyed with f a
  (User Instructions step 2). The book's 146 meq is f a's result (0.3 x 5.5 x 195/2.205); A (195 as
  kg) would give 322. The script keys f a.
- 08: the forms have no SET STATUS box; the book's totals (18, 18, 20) are the program's 18.0, 18.3
  and 19.55 in FIX 0, which the script keys first.
- 09: step 056's KEY ENTRY cell is blank on the tape; its KEY CODE -62 is the decimal point (RCL D
  .0115 x, the formula on page 37, as at 086-091). From power-on the first f E sets print mode and
  shows 1.; the book's first f E shows -1. (flag already set), so the script presses it twice.
- 10: the same program as Anesthesia (pacs/programs-ul-6797/anesthesia) program 1, "Anesthesia
  Parameters I"; the key codes of both listings agree step for step, and the example is the same.
- 12: the form numbers every tenth step only; steps are counted from the marks. The example's
  inflation rates 7, 7.5, 8 and 8.5 % are keyed with E after years 1-4, as the sample problem lists.
- 13: not the listing of Home Management program 1 of the same title (a 200-step HP-67 listing with
  another example): this one is a 205-step HP-97 tape. Its LABELS box (page 64) gives label addresses
  that fit the 200-step version, not this listing (a comment in the listing). The tax table data
  cards (page 62) are recorded as `# Data card` lines; the harness has no data cards, so the script
  stops the MERGE/PAUSE loop, keys card 2's registers and continues with 2 R/S, as the Home
  Management script does. The example's OTI 90300 is worked out by hand in the book (100000 -
  1500 - 3200 - 5000).

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 9, 02 p. 13, 03 p. 17, 04 p. 21, 05 p. 26, 06 p. 31, 07 p. 36,
08 p. 41, 09 p. 45, 10 p. 50, 11 p. 57, 12 p. 61, 13 p. 67 (and 68). Program 10 is hand-lettered; 08 carries a
hand-drawn body outline.

- 13 draws a second card on PDF page 68: "TAX TABLE CARD 1 (or 2)" with three lines of tax-table ranges and no key
  labels; not a block of its own. Programs 02 and 11 draw no standard title (02 uses the book's program title;
  11 is HP's own Business Decisions Pac card BD03A, "DCF-NPV", pasted into the page; its five labels are put in
  key order, and its white squares decode to 163 = 40 x 4 + 3, so the block gives `pac: 4` and `card: 3`).
- 05's fifth f label begins at the end of the fourth column; it is put in the fifth, the key it names ("e:").
  04's "ENTER, RECALL OR COMPUTE:" is put in the f row at the column it starts in. 09's second title line
  ("Muscle Mass wt. (KG,-lb)→K cap.") is part of the title; its ♂ is the f row and its ♀ the lower line of the
  stacked n label.
- LOOK cells: 08 ("EACH SIDE OF THORAX", and the body outline B, C, D, E, d, e which is not transcribed);
  10 (the second f label "b: gH/ml", the second n label's raised "R/s", the last n label's stray mark);
  11 (the faint "i (%)", and the small arrows of "CF→NPV" and "→n").
- Every program has a drawing.
