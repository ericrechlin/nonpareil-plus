# EE (Lab) (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-eelab.pdf`, 64 PDF pages,
  SHA-256 `eda137f837b7c1e24fa51d8d9bcc23a5e9c64697cfba551247ac176e52da1b63`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / EE (Lab)".
- Back cover: "Reorder No. 00097-14025 Printed in U.S.A. 00097-90200" (no date
  printed on the cover, the back cover or the inside pages).
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. Where the KEY ENTRY as printed differs
from the ROM's mnemonic for the same code, the entry is kept as printed and a
`# ...` comment after the step says why (see the LOOK notes below).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Wire Table | 1-4 (5-8) | 104 | 67 | sample problems (A)-(C), page 2 |
| 02 | Ohm's Law | 5-8 (9-12) | 108 | 67 | sample problems (1)-(2), page 6 (problem (2)'s keystrokes misprinted, see notes) |
| 03 | Reactance Chart (Nine Equations) | 9-13 (13-17) | 206 | 67 | sample problems (1)-(9), page 10 |
| 04 | Coil Calculations | 14-18 (18-22) | 217 | 97 | sample problems 1-7, page 15 |
| 05 | Complex Impedance Calculator - AC Circuit Calculator | 19-23 (23-27) | 224 | 67 | sample problem, page 20 |
| 06 | Wye-Delta Transformations | 24-28 (28-32) | 128 | 67 | FAILING: sample problem, page 25; all pass except Za, printed 2388.9, where the 97 prints 2388.92 (FIX 2; 3750.60/1.57 = 2388.92) |
| 07 | RC Timing | 29-33 (33-37) | 112 | 67 | sample problems 1-2, page 30 |
| 08 | Series R-L-C Circuit Analysis Program | 34-38 (38-42) | 222 | 67 | sample problem, page 35 |
| 09 | Passive High and Low Pass Composite Filter Design | 39-43 (43-47) | 189 | 67 | sample problems (1)-(2), page 40 |
| 10 | "L" Attenuator (Generator Impedance Greater than Load Impedance) | 44-47 (48-51) | 77 | 67 | sample problems 1-3, page 45 |
| 11 | 1% Resistance Value Subroutine | 48-51 (52-55) | 28 | 67 | sample entries, page 49 (step 001's label filled in, see notes) |
| 12 | Wheatstone Bridge | 52-55 (56-59) | 86 | 67 | sample problems 1-2, page 53 |

File names drop the apostrophe of "Ohm's" and the quotes of "L". Book pages
56-58 (PDF 60-62) are blank NOTES pages. No program uses two cards or a data
card.

## Notes

- Printed output. Where a program prints (PRTX on the 97, a pause on the 67),
  the 97 script sets the print switch and checks the printed lines with
  `print:`; the 67 script is hand-written without them and checks the displays.
- 01: step 090 is printed `STO D` with KEY CODE 33 15 (STO E). KEY ENTRY, the
  RCL D at step 095 and the register box (D Iamps) settle 33 14; with 33 15
  example (C) cannot work (comment on the step).
- 02: the form has no SET STATUS box. Problem (2)'s keystrokes are printed
  "A 12 E .25 B = 576": as printed 12 is stored as ohms and .25 B shows 0.25.
  The problem ("power at 12 volts"), 576 = 12²/.25 and the following cases
  (.5 E B = 288 ...) settle 12 D .25 E B; the script keys that, with a comment.
- 03: the form is headed "97 Program Listing" with HP-67 codes. Step 187's code
  is printed 35 25 11 (not a 67 instruction); KEY ENTRY g LBL a and the other
  g LBL steps settle 32 25 11. The form's SET STATUS (flags 2 and 3 on, display
  "varies") is not keyed: flag 2 is never tested and every entry sets flag 3.
- 04: printed results pause on the 67, and a key pressed in a pause is lost;
  the 67 script waits between problems.
- 05: the book's boxed E↑ is the ENTER key, "(E↑) A" the program's complex
  enter on A. f B (STO) and f C (RCL) pause for a register digit; the script
  keys it after `wait: 2`. Step 197 is written over a crossed-out entry and
  step 088's g is blotted; the codes (and the pattern at steps 179-180) settle
  them. Both scripts are hand-written (the 67 keys shifted functions by their
  key positions).
- 06: step 003 is printed `h x↔y` with code 35 22 (h RTN); KEY ENTRY and the
  same STO / x↔y / STO pattern in routines B and C settle 35 52 (comment). Za
  is printed 2388.9 in the book; the program prints 2388.92: kept as printed,
  failing (a rounding in the book).
- 07: as printed, solving for V2 (A, steps 005-015) computes
  Vi/((1 - e^(-t/RC)) + V1) + V1, which agrees with page 30's formula only when
  V1 = 0; kept as printed with a `# Note:`. The examples do not solve for V2.
- 08: B runs the i(t) loop without end; the 97 script checks the first three
  printed values, then stops it (`stop: R/S`). Steps 125 and 219 are printed
  "STO i" / "RCL i" with codes 35 33 / 35 34 (STO I / RCL I), comment.
- 09: step 064's 1 is written like "i"; code 01 and the same f GSB 1 at steps
  051, 059 settle it. The book shows "0.00" after f a; in the form's ENG 3 the
  display is 0.000 00.
- 10: the form is headed "97 Program Listing" with HP-67 codes, and has no SET
  STATUS box. The minimum loss of problems 2 and 3 is not printed, so not checked.
- 11: the form's title reads "1% RESISTANCE VALUE SUBROUTINE" (contents page:
  "Resistor"). Step 001 is printed `*LBL __  3_ 25 __`: the label is left for
  the user to fill in (page 50). It is transcribed as LBL A (31 25 11) so the
  example can run; `# Note:` and a comment on the step say so.
- 12: SET STATUS ENG 2; the scripts key it first (hand-written per model). The
  book writes the ENG 2 display as "1.00E00".

LOOK notes (each has a comment on its step and stands as printed):

- 03 steps 021, 023, 025, 090, 169, 171, 173: "f X≠Y" with code 31 61, which is
  f x≠0 on the 67 (the 67 has no f x≠y; steps 034-038 write it "f X≠0" with the
  same code). Step 050: "f X<Y" with code 31 71 (x<0, as at step 005). The
  codes are kept; all nine sample problems pass.
- 04 step 155: "ln x" (ROM LN).
- 06 step 078: "RCL Σ+" (ROM RCLΣ).
- 07 step 004: "RS" (R/S).
- 11 steps 005, 015: "LAST X" (ROM LSTX).

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 7, 02 p. 11, 03 p. 15, 04 p. 20, 05 p. 25, 06 p. 30, 07 p. 35,
08 p. 40, 09 p. 45, 10 p. 50, 11 p. 54, 12 p. 58. Programs 04, 06-09 are hand-lettered; the rest are typed.

- Programs 01, 02, 03, 05 and 10 draw no title; the book's program title is used (a # comment in the block).
- Program 11 labels no key: its drawing is two lines of text only.
- LOOK cells: 06 (the fourth and fifth labels are pictures of a triangle a b c and a Y 1 2 3, written
  →▽ and →Y); 08 (the first letter of "L(t)" could be I or ℓ).
- Every program has a drawing.
