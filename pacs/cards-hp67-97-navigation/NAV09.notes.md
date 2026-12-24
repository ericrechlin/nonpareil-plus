# NAV09 - Bearing Line of Position (Navigation Pac I, program 9)

## Sources
- Listing: pacs/manuals-hp67-97/67-navigation.pdf, L09-01/L09-02 = PDF pages 126-127.
- Instructions/examples: manual pages 09-01..09-04 = PDF pages 54-57.

## Card identity (picture on PDF page 54)
- Card ID: NAV-09A; title: BEARING LINE OF POSITION.
- A: L1↑λ1:Z1  B: L2↑λ2:Z2  C: C↑S↑T→L,λ  D: →L,λ  E: (blank).
- No f-shifted labels a-e printed on the card; listing LABELS table a-e blank.

## Program
- 169 steps (001 *LBLA .. 169 RTN). Labels: A, B, C, D, 2, 3, 4, 5, 6.
- SET STATUS (L09-02): DEG, FIX, n = 4; flags 0-3 OFF. Transcription uses `@fix 4`.
- Register map (L09-01): R1 λ2,λ1; R2 α2; R3 L2,L1; R4 δ2; R6 Z2; R7 Zn2; R8 0; R9 0;
  S0 λ2; S1 λ1; S2 α1; S3 L1; S4 δ1; S5 L2; S6 Z1; S7 Zn1; S8 0; S9 0; A D,L; B C,λ; C 360.

## Glyphs zoomed (2x crops of the 400 ppi scan)
- 002, 005, 043 HMS→: arrow head, not the HMS+ cross.
- 119, 133 →HMS (arrow before HMS).
- 007, 012, 017, 024, 046 digit 0 (slashed zero); 010-012 = 3 6 0 → STOC matches register map C = 360;
  016-017 = 9 0 ("Store Z1 + 90" comment).
- 011 digit 6 prints E-like (faint); 360 confirmed by register map.
- 034 STO0, 093 RCL0, 120 RCL0: slashed 0 (not 8); register 0 holds λ2 from B routine (033 X⇄Y, 034 STO0).
- 066 GTO4, 074 GTO6, 152 SIN⁻¹, 149 R↑ vs 143/155/157 R↓ checked.
- Step-number continuity checked at every strip boundary (019/020, 038, 056/057, 075, 094, 112/113, 131, 150, 168/169).

## Unresolved steps
- None.

## Closed-loop check
- `pac_transcription.py check`: 169 steps, ROM PRINT: PRGM equals transcription: PASS.

## Examples
- Example 1 (PDF p.55, stationary fix, San Luis Obispo Bay): 35.0948 ENTER 120.4231 A, 346 R/S,
  35.0932 ENTER 120.4338 B, 318.9 R/S, D → 35.0758; R/S → 120.4157.
  HP-97 PASS (2/2 expects), ROM-written card reloaded: HP-97 PASS, HP-67 PASS.
- Not used: Example 2 (PDF p.55, Tillamook Bay). It enters one bearing on this card and then the
  published outputs (45.0036, 124.3040) come from the separate "Fix from Two Lines of Position" card
  (load card, 0 A, R/S). No output of this card is published, so nothing can be checked here;
  needs a card-chain check.
- Running-fix path (C: course, speed, time) has no published example; untested.

## Printed-only values
- None; the program has no PRTX. Outputs are left in the display at R/S stops.
