# Industrial Engineering (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-industrial.pdf`, 80 PDF pages,
  SHA-256 `cc977818ead058c114ae7d6f30551ffdfdb61d7f6555222bba8119052a88e44a`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / Industrial Engineering".
- Back cover: "Reorder No. 00097-14035 Printed in U.S.A. 00097-90210 Revision D 11-78".
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. File names use the title printed on
Program Description I (01's "/" is written " - " in the file name; 06's x̄ is
"X-bar").

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Discounted Cash-Flow / Present-Value Analysis | 1-7 (5-11) | 224 | 67 | sample problems, pages 2-4 (IRR 15.00; PV 78.82 / -83.72 and IRR 14.49; payout n 5.01) |
| 02 | Depreciation Schedules | 8-19 (12-23) | 220 | 97 | examples 1-2, pages 13-15 (SL, SOYD, DB for years 1 and 15; crossover 18, SL year 19) |
| 03 | Invoicing and Inventory Control | 20-24 (24-28) | 107 | 67 | sample problem, pages 21-22 (data-card registers keyed in; sub-total units printed on the 97) |
| 04 | Production Monitor & Record | 25-30 (29-34) | 221 | 67 | sample problem, page 27 (week, month, year; recalls printed on the 97) |
| 05 | Learning Curve | 31-34 (35-38) | 65 | 67 | sample problem, page 32 |
| 06 | X-bar and R Control Charts | 35-41 (39-45) | 157 | 97 | example, pages 37-38 (results printed on the 97) |
| 07 | Single- and Multi-Server Queues | 42-50 (46-54) | 214 | 97 | examples 1-2, pages 46-47 (results printed on the 97) |
| 08a | Two Way Analysis of Variance (with Replications) Fixed Effects Model (card 1) | 51-55 (55-59) | 224 | 97 | sample problem, page 52, both cards: card 2 read during the run (`card:`) |
| 08b | Two Way Analysis of Variance (with Replications) Fixed Effects Model (card 2) | 51-56 (55-60) | 103 | 97 | run by the 08a script (`card:`), no script of its own |
| 09a | Multiple Linear Regression for 3 Independent Variables (card 1) | 57-64 (61-68) | 183 | 97 | examples 1-3, pages 58-60, both cards: card 2 read between runs (`load:`) |
| 09b | Multiple Linear Regression for 3 Independent Variables (card 2) | 57-66 (61-70) | 224 | 97 | run by the 09a script (`load:`), no script of its own |
| 10a | Simultaneous Equations in Six Unknowns (card 1) | 67-72 (71-76) | 224 | 67 | FAILING: solution and c1-c5 (pages 68-69) and 35 of 36 inverse elements (page 69) pass; inverse row 1, column 5 is printed -.00381044, the calculator shows 0.00381044 (printed sign error, see notes) |
| 10b | Simultaneous Equations in Six Unknowns (card 2) | 67-74 (71-78) | 166 | 67 | run by the 10a script (`card:` after a keyboard MERGE), no script of its own |

## Notes

- Long runs. 01's f a (Newton iterations shown in PAUSEs), 02's f D crossover
  search, 09's card-2 C and others run for a long time with a blank or pausing
  display; the scripts `wait:` before checking. 01 needs over 60 s of emulated
  time on the 97 against under 30 s on the 67 (not investigated).
- Printed output. Where a program prints (PRTX on the 97, a pause on the 67),
  the 97 script sets the print switch to MAN and checks the printed lines with
  `print:`; the 67 script is hand-written without them.
- 01: the intermediate PAUSE values of the IRR iteration (10.56, 14.58, 15.00)
  are not checked, only the result.
- 02: step 187 looks like "RCL6 36 06" on the 97 tape; the tape's 8 has the
  same glyph at step 152 (STO8) and R8 holds FACT/LIFE: transcribed RCL 8
  (36 08), comment on the step; the crossover example confirms it.
- 03: the book keys its data-card registers in by hand (R4 10000.0231,
  R5 15000.1215, S4 25000.0635), recorded as `# Data card (page 21)`. Both
  scripts are hand-written (P⇄S is f CHS on the 67, f CLx on the 97). The
  sub total is printed "3500*** / 26005": the display shows 26005.00 (DSP 2),
  the 97 checks `print: 3500. ***`. SET STATUS reads FIX with no digit count.
- 04: printed "PRODUCTION MONITOR & RECORD PROG #1", page 26 headed
  "Revision A". Step 005 (H←, 31 74) is the revision's optional h.ms-to-hours
  step (page 26 says to delete it if unwanted); it is kept, so the scripts
  convert the book's decimal hours with →H.MS before R/S (a `# Note:` says so).
  After W/DATA (steps 139, 178) the display shows Crd with no card fed; the
  scripts press CLx to clear it before going on.
- 05: the book gives α as ".8960"; the script checks 0.90 (FIX 2), then keys
  DSP 4 (not one of the book's keystrokes) and checks 0.8960.
- 06: labels E, a, b and c each occur twice, as printed (the search runs
  forward from the current step).
- 07: labels B, C, D, c and d each occur twice, as printed. Step 125's KEY
  ENTRY is faded ("STC7"); KEY CODE 35 07 settles STO 7 (comment on the step).
  Example 1 prints μ as "0.5 ***" where FIX 2 prints 0.50 (as the same routine
  prints 1.20, 3.00, 2.40): the 97 script checks `print: 0.50 ***`, with a
  comment; the value is the book's, only its printed form differs.
- 08: two cards. Card 1's C prints SS total, row and col and ends in a PSE at
  step 224; card 2 is read in that pause (a new program, run from its step 001)
  with `card:`. SS int (19.38) and SS error (18.50) are printed while the
  harness is still reading the card and are not checked (`print:` after
  `card:` only sees later lines); the other 14 card-2 lines are. The 67 script
  is hand-written (its PRTX pauses cannot be caught as steady displays): cell
  displays and the final ω² int 0.0722. The card 2 form has no SET STATUS.
- 09: two cards, changed between runs (`load:`); after each load the scripts
  key DSP 3 (card 2's SET STATUS, FIX 3). The book gives t̂ = 60.50 in
  example 1; FIX 3 shows 60.499 (60.4985), so the script keys DSP 2 for that
  check. Example 2's a is written "1.000....-8": the 97 prints 1.000000000-08
  (SCI 9 fallback). Where the book reloads its data card before f c, the
  script re-enters the data with card 1 (`load:`), which rebuilds the same
  registers. The 97 print switch is MAN where the book says NORM.
- 10: two cards. The book merges card 2/2 in the PAUSE after g MERGE (steps
  053-054); a `card:` there never merged on the emulator (tried right after
  v5 R/S and after waits of 0.2-2.4 s: the card loaded as a new program and
  the run ended in Error). The scripts use the book's missed-card route
  (g MERGE, read card 2/2, R/S, shows A55), as highmath 06 does. `# Note:`
  lines in 10a say when each card is read.
- 10, printed error: page 69 prints the inverse's row 1, column 5 as
  -.00381044 and row 5, column 1 as +.00381044; the inverse of a symmetric
  matrix is symmetric, and a direct solve gives +0.0038104. Kept as printed;
  the one failing check. Row 5, column 3 is overstruck, read -.00859995 from
  its symmetric element (row 3, column 5), confirmed by the run. The book says
  "identity matrix of order 5" for the 6 x 6 matrix; the determinant
  6.812303266 x 10^17 is computed by hand from c1-c5 and not scripted.
- 10: KEY ENTRY kept as typed ("h X:I", "STO(i)", "g LBLfa", "GTOfa",
  "g GSBfe"). Five blotted cells were settled from KEY CODE (card 1 steps 069,
  158; card 2 steps 057, 077, 089), comment on each. After transcription the
  listings were compared with highmath 06a/06b (the same program): key codes
  identical on every step of both cards.

LOOK notes (the KEY ENTRY spelling differs from the ROM's printer mnemonic;
each has a comment on its step and stands as printed):

- 01 step 223: printed "- X -" (31 84, the 67's -x- key; PRTX on the 97).

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 9, 02 p. 20, 03 p. 27, 04 p. 32, 05 p. 37, 06 p. 43, 07 p. 52,
08a p. 57 (top), 08b p. 57 (foot), 09a p. 65, 09b p. 66, 10a p. 74. Programs 03, 04, 05, 08a/08b are
handwritten.

- 02 draws a second card on PDF page 21: blank, so not a block of its own. 03's drawing prints no title; the
  book's program title is used.
- 08a and 08b are the two cards of one page: card 1 at the top of PDF page 57, card 2 (no key labelled, "AUTO -
  READ") at its foot. 09a and 09b are "Card 1" (p. 65) and "Card 2" (p. 66).
- 10b has no drawing of its own: the book draws only "CARD 1/2" (PDF page 74); its block cites that page and
  labels no key.
- LOOK cells: 01 (the first n label "n; F_j,..." partly cut off); 06 (overbars of the second and third f
  labels run together); 08a (first letter of the first n label, r or γ); 10a ("RCL (for card 2/2)" printed
  outside the card is not in any cell).
