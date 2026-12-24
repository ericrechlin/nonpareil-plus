# NAV10 - Two-Angle Line of Position (Navigation Pac I, program 10)

## Sources
- Listing: pacs/manuals-hp67-97/67-navigation.pdf, L10-01/L10-02 = PDF pages 128-129.
- Instructions/examples: manual pages 10-01..10-04 = PDF pages 58-61 (example from Bowditch p.282).

## Card identity (picture on PDF page 58)
- Card ID: NAV-10A; title: TWO-ANGLE LINE OF POSITION.
- A: LA↑λA  B: ∠ZAC→L,λ  C: LC↑λC:ZC→Z  D: ∠ZCE→L,λ  E: LE↑λE.
- No f-shifted labels printed on the card; listing LABELS table a-e blank (it prints D as "∠ZCD→L,λ").
- The listing nevertheless contains 165 *LBLe (undocumented entry; not reached by any GSB/GTO in the
  program). Transcribed as printed.

## Program
- 206 steps (001 *LBLA .. 206 RTN). Labels: A, B, C, D, E, e, 2, 3, 4, 5.
- SET STATUS (L10-02): DEG, FIX, n = 4; flags 0-3 OFF. Transcription uses `@fix 4`.
- Register map (L10-01): R0 λA; R1 LA; R2 ∠ZAC,α1; R3 ZA; R4 d,δ1; R5 λC; R6 LC;
  S0 λE; S1 LE; S2 ∠ACE,α2; S3 ZE; S4 d,δ2; S5 λC; S6 LC; A ZC. R8 = "Hc" per comment at 077.

## Glyphs zoomed
- 002, 005, 009, 012, 023, 039 HMS→ (arrow); 155, 158 →HMS.
- 003 STO0, 048 RCL0, 115 RCL0, 180 STO0: slashed zero, not 8 (register 0 = λA).
- 077 STO8 / 102 RCL8: 8 (comment "Store Hc").
- 121 RCL6: printed faintly and looks E-like (top bar with a hooked right end, faint lower-right
  stroke trace, same faded-6 shape as other 6s in these listings). Read as 6: data flow 120 RCL1 (LA)
  121 RCL6 (LC) 122 - ; register E is never stored by the program. Supporting negative evidence only
  (not used to choose): a scratch build with 121 RCLE gives 79.0806 instead of the published 40.2954.
- 152 0 (slashed closed oval, not 9; comment "a = 0" at 153 STO9); 174-175 9 0.
- 165 *LBLe lowercase e (clear at 2x zoom).
- 176 ST-7 (ST minus 7).
- 189, 192, 197 R↑; 106, 150, 163, 171, 173 R↓.
- 196, 199, 201, 205 X⇄I (not X⇄Y).
- Step continuity checked at all strip boundaries (020, 039, 056/057, 076, 095, 112/113, 132, 151, 168/169, 188).

## Unresolved steps
- None.

## Closed-loop check
- `pac_transcription.py check`: 206 steps, ROM PRINT: PRGM equals transcription: PASS.

## Examples
- Example 1 (PDF p.60, Bowditch p.282 Hanford Channel), keystrokes as published:
  40.3130 ENTER 164.3442 A; 40.2200 ENTER 164.2818 C; 190 R/S;
  85.45 B → 40.2954, R/S → 164.2628; 40.2342 ENTER 164.2112 E; 35.10 D → 40.1732, R/S → 164.2920.
  HP-97 PASS (4/4 expects); ROM-written card reloaded: HP-97 PASS 4/4, HP-67 PASS 4/4.
  Note: the station table lists South Baker Range Light at 164°37'.7W but the published keystroke is
  164.3442; the scenario keys what the keystroke column prints.
- Not checked: final fix 40.3132 / 164.2727 (PDF p.60) comes from the separate "Fix from Two Lines of
  Position" card (0 A, R/S) using the two LOPs left by this card; needs a card-chain check.

## Printed-only values
- None; no PRTX in the program.
