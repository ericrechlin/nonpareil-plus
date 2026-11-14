# SU17A - Geographic to Lambert (Surveying Pac section 17)

## Sources
- Listing: pacs/manuals-hp67-97/67-surveying.pdf L17-01/L17-02 (PDF pages 160-161).
- Instructions and example: PDF pages 106-108 (manual 17-01..17-03); Table 1 of zone constants PDF 109-114.
- Data card register printout: L17-05 (PDF page 164), transcribed in SU17.data.txt.

## Card identity (PDF 106 card pictures)
- SU1-17A1 "GEOGRAPHIC TO LAMBERT": A phi, B lambda, C ->x,y, D ->k,theta; E and a-e blank.
- SU1-17A2 "LAMBERT TO GEOGRAPHIC" (= SU17B): A x, B y, C ->phi,lambda, D ->k,theta.
- SU1-17A3 "LAMBERT DATA" (data card, no labels; Alaska zone 10 supplied with the pac).
- File IDs used: SU17A (SU1-17A1), SU17B (SU1-17A2), SU17.data.txt (SU1-17A3).

## Program
- 140 steps (001 *LBLA .. 140 R/S). Labels A, B, C, D.
- SET STATUS (L17-02): DEG, FIX, n = 4; flags 0-3 all OFF. Transcription has `@fix 4`.
- Register map (L17-01): R0-R9 = L1-L10, RA = L11, RB phi, RC lambda, RD 3600 (later 60),
  RE s/R, RI theta; S0-S9 = C1-C10.
- Closed-loop check: PASS (ROM PRINT: PRGM equals transcription, 140 steps).

## Glyphs reviewed (zoomed)
- 011-014 `3 6 0 0` STOD (register map D = 3600); 017-022 `6 6 2 4 0 0` (017 open-top 6, not 8;
  0s slashed).
- 024 `X>0?` (zoomed, `>` and slashed 0 clear).
- 056-057 `6 0` STOD (comment "60").
- 075-076 `EEX 8`: the 8 is closed top and bottom (not 6/0). The listing misprints step 076's
  number as "075" (two consecutive "075" lines); continuity 074 -> 077 makes it step 076.
- 083 RCL9 (comment L10) and 086 RCL8 (comment L9) agree with the register map.
- 118 P⇄S: the S is blurred like a 3 on the scan; P⇄3 is not an instruction, and comment C5
  at 119 (secondary S4) confirms P⇄S RCL4 P⇄S.
- All `x` glyphs are × (multiply).
- No unresolved steps.

## Data card
L17-05 is the PREG printout of the supplied data card (primary, then P⇄S PREG for the secondary
bank). Every digit is legible; values recorded in SU17.data.txt. R0-RA agree with Table 1,
ALASKA zone 10 (code 5010), PDF 109. The printout (FIX 9) shows L5 as 0.999848064; Table 1 gives
.9998480641, which the scenario stores (as SU18A does for its T5). Re-running both SU17A and
SU17B scenarios with the printed 0.999848064 instead also passes on both models (scratch test),
so the examples do not depend on that hidden digit. The secondary bank (S0-S9) is keyed via
`press 31,42/16,-51`, the primary bank keyed, then WDTA + `data write`, CLRG (`press 31,43/16,-53`),
`data read`, and R0/RA recalled to show the card restored them.

## Examples (SU17A.examples)
PDF 107: Alaska zone 10, phi 54°27'30"N, lambda 164°02'30"W.
- 54.273 A (prints 54.2730), 164.023 B (prints 164.0230), C -> x 5533424.385 (printed),
  y 1473805.130 (display): `expect 1473805.130` PASS on HP-97 and HP-67.
- D -> k 1.0003 (printed), theta 9.3148 (display): `expect 9.3148` PASS on HP-97 and HP-67.
- Plus data-card checks (Crd, cleared 0.0000, restored 3000000.000 and 44.0000), all PASS on both.
- Result: 2/2 published display values PASS on HP-97 and HP-67; ROM-written card passed
  cross-model checks.

## Printed outputs (SU17A.outputs, SU17A.setup, SU17A.s2.setup)
np-pac-outputs PASS on both models: A 54.2730***; B 164.0230***; C 5533424.385***, 1473805.130***;
D 1.0003***, 9.3148*** (HP-97 paper rows exact; HP-67 pause displays in order). The extra setup
between A and B checks `recall A` = 44.0000 (L11 from the data card) because every setup needs an
expect; the display after A/B (HMS-> decimal values 54.4583 / 9.5299...) is not published.

## Not used
- The "east longitude as negative" path (024 X>0? false branch) has no published example.
- Making data cards for other zones from Table 1 (PDF 108-114): no published outputs.
