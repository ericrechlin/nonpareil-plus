# NAV11: Fix from Two Lines of Position (Navigation Pac I, program 11)

## Sources
- Listing: `pacs/manuals-hp67-97/67-navigation.pdf` PDF pages 130-131 (L11-01, L11-02).
- Instructions and examples: PDF pages 62-71 (manual 11-01 to 11-10; plots on 11-04, 11-06, 11-08, 11-10).

## Card identity (card picture, PDF page 62)
- Card ID: **NAV-11A**. Title: FIX FROM TWO LINES OF POSITION. One card (220 steps, two sides).
- Under A: `C↑S↑T→L,λ`. Under C: `ΔD;Z_D`. Under D: `→ΔD';Z_D'`. B and E are blank.
- Above E (gold, f-shifted e): `→L,λ`. No other f-shifted labels.
- Listing label table (L11-02): A `→L,λ`, a `C↑S↑Δt`, C `→D,Z_D`, D `→ΔD',Z_D'`, e `→L,λ`.

## Program
- 220 steps. SET STATUS (L11-02): flags 0-3 OFF, DEG, FIX, n = 4 (`@fix 4`).
- Closed loop (`pac_transcription.py check`): **PASS** (ROM PRINT: PRGM equals transcription).
- Registers (L11-01): 0 D, 1 λ2, 2 α2 = GHA2, 3 L2, 4 δ2, 5 L?, 6 λ?, 7 Zn2, 8 Hc2, 9 a2;
  S0 A, S1 λ1, S2 α1, S3 L1, S4 δ1, S5 L?, S6 λ?, S7 Zn1, S8 Hc1, S9 a1; A cos D, B x≠A, C 360,
  D scratch/D, E scratch, I scratch.

## Glyphs zoomed (2x crops of the 400 ppi scan)
- 005, 055, 208: digit `0` (slashed zero, part of 60 / 60 / 90).
- 007, 108, 139 `STO0`; 038, 134, 141 `RCL0`: slashed zero, not 8 (register 0 = D in the map).
- 025 `X=0?`, 051 `F0?`, 065 `SF0`: slashed zero.
- 057, 062 `ST-8`; 093, 096, 114 `RCL8`: open-top 8, not 0; register 8 = Hc and the comment
  "replace Hc with Ho" sits beside 050-063.
- 053, 059 `RCL9` (9, not 3/8): register 9 = intercept a, divided by 60.
- 002 `HMS→` (arrow after HMS); 150, 155 `→HMS` (arrow before HMS).
- 018, 020 `GSBc`, 187 `*LBLc`; 026 `GTOd`, 035 `*LBLd`; 034 `GTOb`, 044 `*LBLb`; 050 `*LBLe`:
  lowercase letters, consistent with the matching labels.
- 023, 124, 158 digit `1` (before →R); 029-032 `5 7 . 3`.
- 167, 170, 172, 176 `X⇄I` (I, not Y); 164, 212 `STOI`; 219 `RCLI`.
- 143 `X≤Y?`; 136 `*LBL8` (target of 130 `GTO8`); 147 `*LBL7` (target of 144 `GTO7`).
- Step 189 is printed with step number "199" on L11-02 (step-number misprint; it sits between
  188 and 190 and the sequence is otherwise continuous). Instruction is `÷`.
- Strip boundaries checked for continuity: 019, 038, 057, 075, 094, 113, 129, 145, 169, 184, 200.

## Unresolved steps
None.

## Examples
None of the manual's examples can be run by this harness on NAV11 alone. The program takes
no keyed LOP data: it reads both lines of position from registers left by the LOP programs
(second LOP in primary 1-4, 7-9; first LOP in S1-S4, S7-S9 after a manual P⇄S). Those
values (GHA, declination, full-precision Hc, Zn, a) are not published; only rounded Zn, Hc
and a are printed. The harness also has no P⇄S key, so the secondary registers cannot be
loaded by hand. `NAV11.examples` therefore holds the four manual examples as chained
scenarios: the other programs' keystrokes and printed outputs are comments, and only the
NAV11 keystrokes and expects are live.

| Example | PDF page | Chain (other programs) | NAV11 input | Published NAV11 outputs |
|---|---|---|---|---|
| 1 Tasman Sea, two stars | 63-64 | Star Data 5 + Star LOP (Rigil Kent.), P⇄S, Star Data 5 + Star LOP (Procyon) | `0 A`, `R/S` | -40.2551, -160.2228 |
| 2 Sun LOP + course line | 66 | Sun LOP, P⇄S, Two Bearing Fix (DR, 56) | `0 A`, `R/S` | 35.5151, 141.4425 (see sign note) |
| 3 Running fix | 68 | Sun LOP (2250), P⇄S, Star Data 3 + Star LOP (Capella 0355) | `248 ENTER 10 ENTER 5.05 A`, `R/S` | 26.5823, 140.3053 |
| 4 Two Sun sights | 70 | Sun LOP (2145), P⇄S, Sun LOP (2200) | `0 A`, `R/S` | 23.1345, 150.3116 |

Values from other programs (printed in the manual, used only as chain documentation, not
checked by this card): Ex 1 Zn/Hc/a 178.0/10.59/-14.6 and 73.4/10.5643/-14.6; Ex 2 Sun
241.92/12.25/21.68; Ex 3 Sun 235.4/62.0640/-3.1, Capella 310.5/50.4958/-33.5; Ex 4
98.7/86.5325/30.7 and 217.8/89.2154/6.1. The DR positions, dates, GMTs and sextant heights in
the chains are the published inputs to those programs, not to NAV11.

Result: run standalone, `np-stamp-card` gives `HP-97 expected -40.2551, observed Error.: FAIL`
(empty LOP registers), so no example passes yet: 0/4 on HP-97 and HP-67 (HP-67 not reached).
This is the expected outcome until the card chain is wired.

Example 2 sign: the manual prints `141.4425` and "λ 141°44'25" W", but the DR is keyed as
141.2221 CHS (east, since the program shows east as negative, e.g. Ex 1 -160.2228 = 160°22'E), and the 11-06
plot puts the fix just east of 141°30'E. The display is probably -141.4425. The published value
is kept in the examples file and flagged.

Labels C and D (worst-case error ΔD, Z) have no published example; not checked.
`f E` (DR positions already the actual positions) is described on 11-02 and 11-07 with no numbers; not checked.

## Supporting evidence (scratch only, not manual data)
In a scratch folder, `NAV11/`:
- `sim/sim.py`: Python interpreter of the transcribed steps run against synthetic LOPs
  computed from a known true position. Stationary fixes reproduce the true position to
  0.0001 (three cases). Running fixes come within a few arc-seconds of the rhumb-line advanced position.
- ROM run (`synth.transcription` = NAV11 + an appended `*LBLE P⇄S RTN` used only to load the
  secondary registers): synthetic stationary case 1 gave 23.1344 / 150.3116 = truth (PASS).
  Synthetic running fix (248°, 10 kn, 5.05 h) gave 26.43536687 / 140.3007613. The Python
  interpreter with 10-digit rounding gave 26.43536687 / 140.3007614.
  A low-altitude stationary case gave -40.25575 / -160.21476 against truth -40.2548 / -160.2212.
  The 10-digit Python model scatters by a similar amount in the opposite direction
  (-40.25385 / -160.22364). This is ill-conditioning: step 088 takes SIN⁻¹ of a value of 1
  when both LOPs share the same DR. It is not a transcription difference.
- Long runs need `wait` after `key A` (the running-fix case was still running at the default
  200000-tick advance); the examples file includes `wait 3000000` / `wait 1000000`.

## Printed-only values
NAV11 prints nothing (no PRTX). All outputs are displayed (L at R/S 153, λ at RTN 156; ΔD at
R/S 218, Z at RTN 220).

## Open points
- Card chain: Sun LOP (TOC item 7), Star LOP (item 8) with Star Data 3/5 cards, Two Bearing
  Fix / Bearing LOP (item 9), then NAV11, with registers kept between cards.
- A P⇄S keystroke in scenarios (between the two LOPs), which the harness does not support.
- Each chained NAV11 run must start with NAV11's card status (flag 0 clear).
