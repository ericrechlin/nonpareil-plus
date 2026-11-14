# SU17B - Lambert to Geographic (Surveying Pac section 17)

## Sources
- Listing: pacs/manuals-hp67-97/67-surveying.pdf L17-03/L17-04 (PDF pages 162-163).
- Instructions and example: PDF pages 106-108 (manual 17-01..17-03).
- Data card register printout: L17-05 (PDF page 164), transcribed in SU17.data.txt
  (see SU17A.notes.md for the data card discussion).

## Card identity (PDF 106 card picture)
- SU1-17A2 "LAMBERT TO GEOGRAPHIC": A x, B y, C ->phi,lambda, D ->k,theta; E and a-e blank.
  Label table (L17-04) also lists label 0 = s (subroutine).
- File ID SU17B (card SU1-17A2); companion programs SU17A (SU1-17A1), data card SU1-17A3.

## Program
- 154 steps (001 *LBLA .. 154 R/S). Labels A, B, C, D, 0.
- SET STATUS (L17-04): DEG, FIX, n = 4; flags 0-3 all OFF. Transcription has `@fix 4`.
- Register map (L17-03): R0-R9 = L1-L10, RA = L11, RB x, RC y, RD 60/s/phi/w', RE R, RI theta;
  S0-S9 = C1-C10.
- Closed-loop check: PASS (ROM PRINT: PRGM equals transcription, 154 steps).

## Glyphs reviewed (zoomed)
- The strip tool mis-cropped the right column of L17-03 (PDF 162); steps 057-112 were read from
  my own 300 dpi crop (2x) and 600 dpi zoom of 077-093.
- 042-046 `3 6 0 0 0` (comment 36000); 048-049 `6 0` STOD (comment 60); 053-055 `6 0 0`
  (comment 600); 077-080 and 089-092 `3 6 0 0` (comment 3600; 091 is a slashed 0 at 600 dpi).
- 106-107 `EEX 8` (closed 8). 105 *LBL0 with 032-034 GSB0 (label 0 = s).
- 017 →P, 062/099 →R, 100 →P, 018/101 R↓ (arrow down).
- 114 RCL9 (L10) / 117 RCL8 (L9) agree with comments; 129 and 146 RCLD (phi stored at 084).
- All `x` glyphs are × (multiply).
- No unresolved steps.

## Examples (SU17B.examples)
PDF 108 (keys the coordinates computed on PDF 107; no card chain needed, the inputs are keyed).
Data card SU1-17A3 keyed, written with WDTA/`data write`, cleared, read back (same block as SU17A).
- 5533424.385 A -> 5533424.385 (display): PASS both models.
- 1473805.13 B -> 1473805.130 (display): PASS both models.
- C -> phi 54.2730 (printed), lambda 164.0230 (display): `expect 164.0230` PASS both models.
- D -> k 1.0003 (printed), theta 9.3148 (display): `expect 9.3148` PASS both models.
- Result: 4/4 published display values PASS on HP-97 and HP-67 (plus data card checks);
  ROM-written card passed cross-model checks.

## Printed outputs (SU17B.outputs, SU17B.setup, SU17B.s2.setup)
np-pac-outputs PASS on both models: A 5533424.385***; B 1473805.130***; C 54.2730***, 164.0230***;
D 1.0003***, 9.3148***. The setup between A and B checks `recall A` = 44.0000 (L11 from the data
card) as the required expect.
