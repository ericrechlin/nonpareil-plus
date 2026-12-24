# SU19A - Geographic to Alaska 2-9 (Surveying Pac, program 19, card 1 of 2)

## Sources
- Listing: pacs/manuals-hp67-97/67-surveying.pdf, L19-01/L19-02 = PDF pages 172-173.
- Data card printout: L19-03 "Data Card—Geo to Alaska 2-9" = PDF page 174 (SU19A.data.txt).
- Instructions/examples: manual pages 19-01..19-03 = PDF pages 124-126.

## Card identity (pictures on PDF page 124, zoomed at 300 dpi)
- Program card **SU1-19A1** GEOGRAPHIC TO ALASKA 2-9. A: Z  B: φ  C: λ  D: →x,y  E: →Δα,k;
  no f labels.
- Data card **SU1-19A2** DATA CARD - GEO TO ALASKA 2-9 (no labels).
- Companion cards: SU1-19A3 ALASKA 2-9 TO GEOGRAPHIC (= SU19B), SU1-19A4 DATA CARD - ALASKA 2-9
  TO GEO. (All four cards carry "A" IDs; file IDs follow the brief: geo->grid = A, grid->geo = B.)
- Listing LABELS table (L19-02): A Z, B φ, C λ, D →x,y, E →Δα,k; 0 Used, 1 Used.

## Program
- 224 steps (001 *LBLA .. 224 RTN). Labels A-E, 0 (016), 1 twice (021 and 213, as printed:
  GTO1 at 015/019 reaches 021; every GSB1 at 047-161 searches forward to 213).
- A: C = Z, CM = 4Z + 134 -> E; C = 6E5 (Z = 9), 7E5 (Z = 7), else 5E5. The digit before *LBL1
  is terminated by the label (5 / *LBL1 / EEX 5 gives 5 x 1E5), confirmed by the example.
- SET STATUS (L19-02): DEG, FIX, n = 4; flags 0-3 OFF. `@fix 4`.
- Register map (L19-01): R0-R9 C0-C9, S0-S9 C10-C19, A φ, B λ, C c, D cos² φ, E used, I x.

## Glyphs zoomed (2x zoom strips)
- 003-008 `4 × 1 3 4 +`; 012 X≠Y? (conditional before GTO0, not X⇄Y); 018 X=Y?.
- 042-044 `2 0 CHS`; 051-053 `. 3 6`; 061-064 `2 CHS RCL3 0`; 091 `6`; 118 `0`;
  130-133 and 179-182 `3 6 0 0`; 157-160 `9 EEX CHS 4`; 191 `6`; 205-209 `. 9 9 9 9`.
- Step-number continuity checked at every strip boundary.

## Unresolved steps
- None.

## Closed-loop check
- `pac_transcription.py check`: 224 steps, PASS.

## Data card (SU19A.data.txt)
- All 20 constants read; two first readings were corrected by per-glyph zoom (800 dpi, cells
  compared against digits of known value on the same page: the I row 857636.1683 = published x,
  the A row 71.00000000 = φ, the C row 500000.0000):
  - R1: first read 23.66470000 at 110 dpi; the 2nd decimal has the upper-right stroke and diagonal
    of a 0 (it matches the four 0s later in the row; the 6 before it lacks the upper-right
    stroke) -> **23.60470000**. The example cannot check R1 (x changes < 1E-4 between readings).
  - S9: first read 101.2692765; the 2nd-last digit has the upper-right stroke and middle bar of an
    8 (cf. the 8 of 857636.1683; the 6 of "2692" has no upper-right stroke) -> **101.2692785**.
    Supporting data flow: with ...765 the program gives y 6224356.199 (float model) /
    .199 (10-digit model) vs published .322; with ...785 it gives .322.
- Sensitivity of the published outputs (float model, 1E-5 relative change): x checks R3, R4, R5;
  y checks S4, S7, S8, S9 (S6 weakly); Δα/k at the printed resolution check none. R0-R2, R6-R9,
  S0-S3, S5 rest on the visual reading only.
- A-E and I in the printout are left over from the example run; not keyed.
- Harness note: values below 1 are keyed without the leading 0 (`input .0068...`) since "0."
  uses one of the 10 entry digits.

## Examples (np-stamp-card, ROM-written card reloaded into HP-97 and HP-67)
- SU19A.examples, PDF 124: data-card round trip (Crd, 0.0000, Crd, R5 1017862.150, R1 23.6047),
  6 A, 71 B -> 71.0000, 155 C -> 155.0000, D -> y 6224356.322 (display), x 857636.1683 (recall I),
  E -> k 1.0000. HP-97 10/10 PASS, HP-67 10/10 PASS.
- Not used: PDF 125 E after Alaska 2-9 to Geographic (chain SU19B -> SU19A). Note that
  the manual reloads only the program card there: E uses A, D, E, I, C and R3, R6-R9, and R3, R6-R9
  are identical on both data cards.

## Printed outputs (np-pac-outputs, card stamped into scratch only)
- SU19A.outputs (setups SU19A.setup, .lam, .d, .e): B -> 71.0000***, C -> 155.0000***,
  D -> 857636.1683***, 6224356.322***, E -> 2.5013***, 1.0000***; final 1.0000. HP-97 paper PASS
  (1/1, 1/1, 2/2, 2/2), HP-67 pause sequences PASS, finals PASS. (SU19A.setup expects 500000.0000
  after 6 A: the false easting, which is also the C value in the L19-03 printout.)
