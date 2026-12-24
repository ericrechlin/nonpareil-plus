# SU19B - Alaska 2-9 to Geographic (Surveying Pac, program 19, card 2 of 2)

## Sources
- Listing: pacs/manuals-hp67-97/67-surveying.pdf, L19-05/L19-06 = PDF pages 176-177.
- Data card printout: L19-07 "Data Card—Alaska 2-9 to Geo" = PDF page 178 (SU19B.data.txt).
- Instructions/examples: PDF 124-126 (example PDF 125, instructions PDF 126).

## Card identity (picture on PDF page 124)
- Program card **SU1-19A3** ALASKA 2-9 TO GEOGRAPHIC. A: Z  B: x  C: y  D: →φ,λ  E: blank.
- Data card **SU1-19A4** DATA CARD - ALASKA 2-9 TO GEO.
- Listing LABELS table (L19-06): A Z, B x, C y, D →φ,λ; 0 Used, 1 Used.

## Program
- 217 steps (001 *LBLA .. 217 R/S). Labels A-D, 0 (015), 1 (020).
- SET STATUS (L19-06): DEG, FIX, n = 4; flags 0-3 OFF. `@fix 4`.
- Register map (L19-05): R0-R9 C0-C9, S0-S9 C10-C19, A w'', φ; B used; C c; D cos²(φ'); E CM; I x.
- As printed, A has no STOC (SU19A has STOC at 002): it compares 9 and 7 with whatever C holds.
  With the data card's C = 0 (L19-07) zone 6 gets the 500000 false easting; zones 7 and 9 would
  depend on the previous C. Transcribed as printed; not "fixed".
- Steps 203-216 leave ((CM-λ)·0.36)² in E and cos² φ in D for SU19A's E (chain).

## Glyphs zoomed
- 002: blotted glyph read as **4** (filled upper-left, full-height right stroke, no 9-style bottom
  hook; Z×4+134 = CM as in SU19A 003-008, comment "z input"). Reported as the only doubtful glyph.
- 011 X≠Y?, 017 X=Y?; 043-046 / 067-070 / 124-127 / 194-197 `3 6 0 0`; 075-081
  `2 . 7 9 EEX CHS 4`; 087 `3`; 098-099 `EEX 6`; 134-139 `2 4 RCLD ÷ 2 0`; 166 `2`; 207-209 `. 3 6`.
- Step-number continuity checked at every strip boundary.

## Unresolved steps
- None (002 see above).

## Closed-loop check
- `pac_transcription.py check`: 217 steps, PASS.

## Data card (SU19B.data.txt)
- All 20 constants legible after per-glyph checks against the 6 and 8 of R3 -0.006814785 (known
  e'², also on SU19A's card). Checked cells listed in the data file. S0 = 1/101.2692785 rounded,
  S1 = SU19A S8, R6-R9 = SU19A R6-R9. A-E, I print as 0; the scenario stores C = 0 explicitly.

## Examples
- SU19B.examples, PDF 125: data-card round trip (Crd, 0.0000, Crd, R5 -9824.5131), 6 A,
  857636.1683 B -> 857636.1683, 6224356.322 C -> 6224356.322, D then recall A -> 71.0000
  (φ in decimal degrees, register map; 71°00'00" = 71.0000). HP-97 7/7 PASS, HP-67 7/7 PASS.
- λ 155.0000 is printed only (PRTX 202; the program ends at R/S 217 showing cos² φ = 0.1060, not
  published): checked in SU19B.outputs.

## Printed outputs
- SU19B.outputs (setups SU19B.setup, .y, .d): B -> 857636.1683***, C -> 6224356.322***,
  D -> 71.0000***, 155.0000***. HP-97 paper PASS (1/1, 1/1, 2/2), HP-67 pause sequences PASS.

## Open points
- PDF 125 chain: after D, load Geographic to Alaska 2-9 (SU19A program only) and press E ->
  2.5013 *** Δα, 1.0000 *** k.
