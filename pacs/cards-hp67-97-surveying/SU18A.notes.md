# SU18A - Geographic to Transverse Mercator (Surveying Pac, program 18, card 1 of 2)

## Sources
- Listing: pacs/manuals-hp67-97/67-surveying.pdf, L18-01/L18-02 = PDF pages 166-167.
- Data card register printout: L18-05 "Mecator Data" (sic) = PDF page 170 (see SU18.data.txt).
- Instructions/examples: manual pages 18-01..18-05 = PDF pages 116-120 (Table 2 constants
  PDF 119-123; making data cards PDF 118).

## Card identity (pictures on PDF page 116, zoomed at 300 dpi)
- Program card: **SU1-18A1**, title GEOGRAPHIC TO MERCATOR. A: φ  B: λ  C: →x,y  D: →Δα,k
  E: (blank); no f-shifted labels.
- Companion cards: SU1-18B2 MERCATOR TO GEOGRAPHIC (= SU18B), SU1-18A3 MERCATOR DATA (data card,
  no labels; supplied set up for the West zone of Idaho).
- Listing LABELS table (L18-02): A φ, B λ, C →x,y, D →Δα,k; 0 φ, 1 Used.

## Program
- 224 steps (001 *LBLA .. 224 R/S). Labels A, B, C, D, 0 (130), 1 (121).
- SET STATUS (L18-02): DEG, FIX, n = 4; flags 0-3 OFF. Transcription uses `@fix 4`.
- Register map (L18-01): R0 T1, R1 T2, R2 T3, R3 T4, R4 T5, R5 T6, R6 φ, R7 λ, R8 x, S0-S9 C1-C10,
  A Sm, C 3600, D φ2, E λ-T2.

## Glyphs zoomed
- 045-050 `4 . 0 8 3 1` (2x zoom).
- 080-085 `. 0 2 3 5 2` (2x zoom).
- 178-187 `1 . 9 5 8 7 EEX CHS 1 2`: 182 is 8 (closed top in zoom; also 1.9587E-12 = sin²1"/12);
  the speck after 186 "1" is printer noise, not a decimal point (a second decimal point would be
  impossible inside the exponent anyway).
- 088 RCL3 inside P⇄S (comment C4) vs 095 RCL3 primary (comment T4); 091 RCL6 inside P⇄S (C7);
  210 RCL7 and 216 RCL8 inside P⇄S (C8, C9). All consistent with the comment column.
- Step-number continuity checked at every strip boundary.

## Unresolved steps
- None.

## Closed-loop check
- `pac_transcription.py check`: 224 steps, ROM PRINT: PRGM equals transcription: PASS.

## Data card
- SU18.data.txt: all 26 registers from the L18-05 PREG printouts, every digit legible. Primary
  R0-R5 agree with Table 2 Idaho West 1103 (PDF 120). The printout is FIX 9, so values below 1 can
  hide a 10th significant digit. The scenario keys T5 as the Table 2 value .9999333333 (printout
  shows 0.999933333). Harness note: `input 0.9999333333` silently keys only 0.999933333 (the
  leading "0" uses one of the 10 entry digits); `input .9999333333` keys all 10 digits.
  With 0.999933333 the ROM gives x 349231.2942; with .9999333333 it gives the published .2941.
  Hidden digits of e² (S2: .006768657997 / .0067686580 / .0067686579) change nothing.
- SU18A.examples keys S0-S9 via P⇄S and R0-R5, writes a data card side with WDTA + `data write`
  (the "Crd" side-2 prompt is cancelled with CLX as in NAV05), CLRG, `data read`, checks R0/R1.

## Examples (np-stamp-card, ROM-written card reloaded into HP-97 and HP-67)
- Example PDF 117: φ 48.0750941 A, λ 116.2202592 B (the 110 dpi render first misread this as
  116.2203592; the 300 dpi crop reads 116.2202592, matching λ = 116°22'02".592), C, D.
- x 349231.2941 checked at full precision (recall 8). k 1.0000 checked (display).
- **y FULL-PRECISION MISMATCH (negative evidence)**: published 2357247.284 *** y; this ROM gives
  2357247.278 on HP-97 (paper and display) and HP-67 (final display). A float64 model of the
  transcription gives 2357247.2827 and a 10-digit-rounding model 2357247.278, so the
  transcription computes the published quantity; the difference (0.006 ft) is at the 10-digit
  resolution of φ2 in degrees (~0.004 ft per ULP). No reading of the scan (program or data) was
  changed to chase this; the manual itself notes 10-digit precision limits (PDF 118).
  y is therefore checked at FIX 2 (2357247.28 = published value rounded).
- Diagnostic for the PDF 118 second run (chain stand-in, NOT in the committed scenario): SU18B on
  this ROM leaves R6 = 48.13081692, R7 = 116.3673867. Storing those and pressing C, D in SU18A
  gives x 349231.2941 (published .2940), y 2357247.272 (published .272, match), k 1.0000.
- Counts: HP-97 8/8 PASS, HP-67 8/8 PASS (including the data-card round-trip checks: Crd, 0.0000,
  Crd, 500000.0000, 416700.0000; then 2357247.28, 349231.2941, 1.0000).
- Not used: PDF 118 second run (C -> 349231.2940, 2357247.272; D -> -0.2735, 1.0000) needs φ/λ
  left in R6/R7 by SU18B (card chain SU18B -> SU18A).

## Printed outputs (np-pac-outputs, card stamped into scratch only)
- SU18A.outputs (setups SU18A.setup, SU18A.lam.setup, SU18A.d.setup): A -> 48.0751***,
  B -> 116.2203***, D -> -0.2735***, 1.0000***; final 1.0000. HP-97 paper PASS (1/1, 1/1, 2/2),
  HP-67 pause sequences PASS, finals PASS.
- Not observed: C paper rows (y mismatch above). Scratch run of `observe C` with the published
  values: HP-97 PAPER 0 [349231.2941***] ok, PAPER 1 [2357247.278***] FAIL; HP-67 pauses 1/2,
  final 2357247.278.

## Open points
- Card chain SU18B -> SU18A for the PDF 118 second run.
- y full-precision mismatch (0.006 ft) needs a decision; x matches.
- Harness: `input 0.xxxxxxxxxx` drops the 10th decimal (leading 0 counts toward the entry limit).
