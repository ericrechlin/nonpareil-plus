# 29C Navigation (00029-90011) and Statistics (00029-90006): listing comparison and examples

Saved from the final verification report.

| Program | Listing vs book | Examples | Notes |
|---|---|---|---|
| Nav 01 Distance Horizon | identical (54 steps) | PASS 5/5 | FIX 2 set |
| Nav 02 Distance Horizon Angle | identical (41) | PASS 5/5 | FIX 2 set |
| Nav 03 Distance Object | identical (28) | PASS 4/4 | FIX 2 set; 4 s wait after GSB 2 |
| Nav 04 Velocity Triangle | identical (92) | PASS 2/2 | FIX 2 set |
| Nav 05 Course To Steer | identical (97) | PASS 4/4 | FIX 2 set |
| Nav 06 Estimated Arrival | identical (65) | PASS 3/3 | program sets FIX 4 itself |
| Nav 07 Great Circle Nav | identical (64) | PASS 4/4 | faint tape re-read at 300 dpi |
| Nav 08 Great Circle Comp | identical (37) | PASS 2/2 | FIX 4 set |
| Nav 09 Composite Sailing | identical (55) | PASS 2/2 | FIX 4 set |
| Nav 10 Rhumb Line Nav | 2 steps missing in Teenix's dump | 2/4 as transcribed | book p.33 (PDF 37): 86 RCL6, 87 RTN, 88 *LBL6, 89 3 ... 94 RTN; ours goes 86 RCL 6, 87 3 ... 92 RTN, missing 15 12 (RTN) and 15 13 06 (LBL 6); step 66 GSB 6 has no label. Courses shown 85.21 / 349.27 (= 360 - C) vs book 274.79 / 10.73; distances 4135.60, 469.31 pass. With the book's steps restored (scratch copy) all checks pass |
| Nav 11 Rhumb Reckoning | identical (82) | PASS 8/8 | program sets FIX 4 |
| Nav 12 Celestial Navigation | identical (97) | PASS 20/20 | FIX 4 set; listing read at 250 dpi |
| Nav 13 Sight Reduction Table | identical (57) | PASS 8/8 | program sets FIX 4 / FIX 1 |
| Stat 01 Arithmetic | identical (34) | PASS 11/11 | FIX 2 set |
| Stat 02 Basic Statistics | identical (48) | PASS 10/10 | FIX 2; each Σ+ on its own line with a wait |
| Stat 03 Analysis of Variance | identical (42) | PASS 6/6 | FIX 2; f REG keyed as f EEX |
| Stat 04 Chi Square Dist | identical (84) | PASS 6/6 | FIX 2 |
| Stat 05 T Distribution | identical (84) | PASS 2/2 | FIX 2 |
| Stat 06 F Distribution | identical (83) | PASS 2/2 | FIX 2 |
| Stat 07 Poisson Distribution | identical (31) | PASS 3/3 | FIX 2 |
| Stat 08 Parabolic Curve Fit | step 40 differs | 8/12 as transcribed | book p.25 (PDF 29) step 40 ST-9 (23 41 09); Teenix's dump has STO 9 (23 09). All 8 data sums pass; a2 -3.66 vs 16.48, a1 1.85 vs -101.66, a0 2.28 vs 69.66, y(4) -48.83 vs -73.37. With the book's step restored (scratch copy) all checks pass |
| Stat 09 Paired T Statistic | identical (23) | PASS 4/4 | FIX 2; book's "f E" keyed as f CLx (CLEAR Σ) |
| Stat 10 T Statistic 2 Means | identical (48) | PASS 2/2 | FIX 2; each Σ+ on its own line with a wait |
| Stat 11 Chi Square Eval | identical (33) | PASS 3/3 | FIX 2; printed E (20.00) smudged, = 120/6 |
| Stat 12 2 x K Contingency | identical (48) | PASS 3/3 | FIX 2 |

The books print listings as HP-19C printer names (ST-9, RC.3); our keycodes were decoded to names with the 29C key legends and compared step by step. Printed solutions are 19C tape in FIX 2 or FIX 4; scripts set FIX (f SST n) only to show the printed digits. Power-on display was FIX 2 here.

Pages (PDF; examples / instructions / listing): Nav 01 6/7/8; 02 9-10/11/12; 03 13/14/15; 04 16/17/18; 05 19/20/21; 06 22/23/24; 07 25/26/27; 08 28/29/30; 09 31/32/33; 10 35/36/37; 11 38-39/40/41; 12 42-43/44/45; 13 46-47/48/49. Stat (PDF = book + 4): 01 5/6/7; 02 8/9/10; 03 11-12/13/14; 04 15-16/16/17; 05 18/19/20; 06 21/22/23; 07 24/25/26; 08 27/28/29; 09 30/31/32; 10 33/34/35; 11 36-37/37/38; 12 39/40/41.

Unchecked: Nav 04 setup GSBs, Nav 08 GSB 1, Nav 11 GSB 3 time difference (no printed value). Nav 07 inputs keyed with CHS for east longitudes / south latitudes as printed. Nav 10 tape has a stray "+" printer artifact above example 2.
