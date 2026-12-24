# SU18B - Transverse Mercator to Geographic (Surveying Pac, program 18, card 2 of 2)

## Sources
- Listing: pacs/manuals-hp67-97/67-surveying.pdf, L18-03/L18-04 = PDF pages 168-169.
- Data card printout: L18-05 = PDF page 170 (SU18.data.txt). Examples: PDF 117-118.
- pac_listing_crops.py mis-cropped these two pages (strips showed only the page edge); columns
  were cropped by hand from 300 dpi and 600 dpi renders instead.

## Card identity (picture on PDF page 116)
- **SU1-18B2**, title MERCATOR TO GEOGRAPHIC. A: x  B: y  C: →φ,λ  D, E: blank; no f labels.
- Uses data card SU1-18A3 MERCATOR DATA.
- Listing LABELS table (L18-04): A x, B y, C →φ,λ; 0 S, 1 Used, 2 Used.

## Program
- 210 steps (001 *LBLA .. 210 RTN). Labels A, B, C, 0 (176), 1 (190), 2 (200).
- SET STATUS (L18-04): DEG, FIX, n = 4; flags 0-3 OFF. `@fix 4`.
- Register map (L18-03): R0-R5 T1-T6, R6 φ, R7 λ, R8 x, R9 y, S0-S9 C1-C10, A Sm, B used,
  C 60, E w", (φ')'.

## Glyphs zoomed (600 dpi)
- 018-028 `. 3 0 4 8 0 0 6 0 9 9` (= 1/3.28083333 = 0.3048006099).
- 032-044 `. 0 0 9 8 7 3 6 7 5 5 5 3` (= 1/101.2794065).
- 066-072 `. 0 5 0 9 1 2`, 074-080 `6 . 1 9 2 7 6`, 083-092 `1 0 4 7 . 5 4 6 7 1`
  (footpoint-latitude series constants).
- 132-137 `4 . 0 8 3 1`; 161 CHS / 162 STOB / 163 R↓.
- Step-number continuity checked at every column boundary.

## Unresolved steps
- None.

## Closed-loop check
- `pac_transcription.py check`: 210 steps, PASS.

## Examples
- SU18B.examples, PDF 117-118: data card registers keyed (T5 as `input .9999333333`, see
  SU18A.notes.md), written with WDTA/`data write`, cleared,
  read back (as SU18A); 349231.2941 A -> 349231.2941; 2357247.284 B -> 2357247.284;
  C -> 116.2203 (λ D.MS, display). HP-97 8/8 PASS, HP-67 8/8 PASS.
- φ 48.0751 is printed only (PRTX 131): checked in SU18B.outputs.

## Printed outputs
- SU18B.outputs (setups SU18B.setup, SU18B.y.setup, SU18B.c.setup): A -> 349231.2941***,
  B -> 2357247.284***, C -> 48.0751***, 116.2203***; final 116.2203. HP-97 paper PASS
  (1/1, 1/1, 2/2), HP-67 pause sequences PASS, finals PASS.

## Open points
- PDF 118 then reloads SU18A with φ/λ left in R6/R7 by this program (chain SU18B -> SU18A).
