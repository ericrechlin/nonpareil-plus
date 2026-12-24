# NAV03: Dead Reckoning (Navigation Pac I, program 3)

## Sources
- Listing: `pacs/manuals-hp67-97/67-navigation.pdf` PDF pages 102-103 (L03-01, L03-02).
- Instructions and examples: PDF pages 22-27 (manual 03-01..03-06; 03-04 is a chart, 03-06 blank "Notes").

## Card identity (card picture, PDF page 22)
- Card ID: NAV-03A. Title: DEAD RECKONING.
- Bottom row (A-E): A `L↑λ`, B `Cc`, C `Speed`, D `t0`, E `t→t,L,λ,Cc,S`.
- Top row (f-shifted): the picture shows `Print?`, `Var↑Dev` and `Δt→LIST...`.
  In the picture `Print?` sits above A and `Var↑Dev` above B, but the listing
  has `*LBLb` (Var+Dev, steps 001-004) and `*LBLc` (print toggle, steps
  158-167), and the label table on L03-02 and the instructions (step 2 `f B`,
  step 5 `f C`) agree: b = Var↑Dev, c = PRINT?, e = ΔT→LIST. Labels a and d
  are unused. The picture's top-row placement looks shifted by one key; the
  program follows the listing.

## Program
- 167 steps. Closed loop (`pac_transcription.py check`): PASS.
- SET STATUS (L03-02), exactly: flags 0 ON, 1 OFF, 2 OFF, 3 OFF; TRIG DEG;
  DISP FIX, n = 4 (`@fix 4`). Flag 0 = print mode (toggled by `f C`), flag 1 =
  list mode (set by `f E`, cleared by `E`).
- Registers: R0 L, R1 λ, R2 CC, R3 S, R4 Δt, R5 t(i-1), R6 t(i), R7 Li,
  R8 Var+Dev, R9 TC.
- Labels used: A B C D E b c e, 0 (twice), 1, 2, 3, 5, 9.

## Glyphs zoomed and resolved
- 043 `GTO0` and 081 `*LBL0`: zoomed at 3x nearest-neighbour from the 400 ppi
  image; both last glyphs are closed slashed zeros, unlike the pinched 8 of
  003 `STO8`/038 `RCL8`. The comment at 081 is "Course = 90 or 270" and 042 is
  `X=0?` on cos(TC), so 043 must reach 081. That works with the printed `0`
  because the HP-67/97 label search runs downward from the current step:
  GTO0 at 043 finds the second `*LBL0` (081) first, while GTO0 at 027, 130
  and 134 wrap to `*LBL0` at 036. The label table on L03-02 marks 0 "Used"
  and leaves 8 blank, which supports reading 0, not 8.
- 116 `HMS→`: arrowhead smudged (looks like ↓); same pattern as 106/111.
- 096 `ST-1` (STO minus 1): clear.
- 064/065 `8`, `0` (1 8 0 × Pi ÷); 090/091 `6`, `0`; 050/051 `6`, `0`.
- 080 `GTO1` (comment column: display routine at 098 `*LBL1`).
- 158 `*LBLc` lowercase (print toggle).
- Odd but as printed: 129 `F1?` 130 `GTO0` 131 `CLX` 132 `RTN` 133 `F1?`
  134 `GTO0` 135 `RTN` (steps 133-135 are unreachable after 132).

## Unresolved steps
None.

## Examples (NAV03.examples)
The scenario clears flags 0 and 1 explicitly at the start (`clearflag 0`,
`clearflag 1`), so it runs without printing. The program ends each leg with
`CLX` (step 131), so the display after E is 0.0. Checks:
- Course and speed come from R2/R3, which the program stores back at steps
  121/124 (DSP1 format).
- Time, latitude and longitude are left in decimal form in R5/R0/R1. They are
  recalled under `fix 4` and converted with keyboard →HMS
  (`press 32,74/16,35`), which gives the published H.MS/D.MS values.

| Example | PDF page | Inputs | Checked (expect) | HP-97 | HP-67 |
|---|---|---|---|---|---|
| 1 | 23 | 33.40 ENT 120.10 A, 0 ENT 0 f B, 258 B, 15 C, 9 D, 18.30 E | 258.0, 15.0, 18.3000, 33.1022, 122.5660 | 5/5 PASS | 5/5 PASS |
| 2 | 24 | (continues 1) .20 f E, R/S, then `fix 1` | 258.0, 15.0 | 2/2 PASS | 2/2 PASS |
| 3 | 26 | 35 ENT 140.1 CHS A, 0 ENT 0 f B, 56 B, 17.8 C, 3 D, 7 E | 56.0, 17.8, 7.0000, 35.3949, -141.2221 | 5/5 PASS | 5/5 PASS |

12/12 expects PASS on the HP-97 (keyed program and card reload) and 12/12 on the HP-67.
In Example 2 the point where R/S stops the endless list depends on timing, so
only the constant course and speed are checked there.

## Printed outputs (NAV03.outputs, NAV03.setup, NAV03.ex3.setup)
The plan runs with `setflag 0` (print mode, as on the manual card) and `clearflag 1`.
The card was stamped into the scratch dir only:
`scratchpad/NAV03/NAV-03.xml` and `NAV-03.xml.side2.xml`.

| Observe | Published rows | HP-97 paper | HP-67 pause displays |
|---|---|---|---|
| Ex 1, `E` | 18.3000, 33.1022, 122.5660, 258.0, 15.0 | PASS 5/5 (every row) | PASS 5/5 |
| Ex 3, `E` | 7.0000, 35.3949, -141.2221, 56.0, 17.8 | PASS 5/5 (every row) | PASS 5/5 |

Both models report "PASS pac published output plan". There are no `final`
lines because the end display (0.0) is not a published value.

### Example 2 (f E list) not in the plan
`f E` loops until R/S, and `observe` runs about 50M ticks. The HP-97 paper
check must equal EVERY row, and the loop prints far more than the three
published legs. Observed log on the HP-97, with a trial observe listing the
15 published rows: `PAPER 0 [24.0436***]` / `PAPER expected [18.5000***],
observed [24.0436***]: FAIL`. The HP-67 trial passed: `HP67 ordered pause
displays 15/15; final [27.2207]` (still looping). Because a plan line carries
both models, Example 2 was left out. Its printed values (18.5000/33.0920/
123.0250, 19.1000/33.0818/123.0841, 19.3000/33.0715/123.1431) are therefore
not checked on the HP-97. The HP-67 subsequence matched them in the trial.

## Open points
- Example 2's endless list needs an observer mode that checks a paper prefix
  (or stops after N rows) before its HP-97 printed values can be checked.
