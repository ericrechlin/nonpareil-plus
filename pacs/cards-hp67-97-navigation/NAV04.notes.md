# NAV04: Velocity Triangle and Course to Steer (Navigation Pac I, program 4)

## Sources
- Listing: `pacs/manuals-hp67-97/67-navigation.pdf` PDF pages 104-105 (L04-01, L04-02).
- Instructions and example: PDF pages 28-31 (manual 04-01..04-04).

## Card identity (card picture, PDF page 28)
- Card ID: NAV-04A. Title: VELOCITY TRIANGLE AND COURSE TO STEER.
- Bottom row (A-E): A `↔Cc;Speed`, B `↔Set;Drift`, C `↔CMG;SMG`, D `L2↑λ2`, E `S→Cc;Δt;SMG`.
- Top row (f-shifted): a `Var↑Dev`, d `L1↑λ1`, e `→Dist;CMG`; b and c blank.
  This matches the label table on L04-02.

## Program
- 173 steps. Closed loop (`pac_transcription.py check`): PASS.
- SET STATUS (L04-02), exactly: flags 0-3 OFF; TRIG DEG; DISP FIX, n = 2 (`@fix 2`).
  The program uses flag 2 (SF2 at 161/164, tested and cleared by F2? at 070) and
  flag 3 (data-entry flag tested at 008/039/058, CF3 at 160/163). The examples
  clear flags 2 and 3 and set FIX 2 explicitly at the start. Flags 0/1 are unused.
- Registers: R0 Dev, R1 Var, R2 Cc, R3 L1, R4 Set, R5 λ1, R6 L2, R7 λ2,
  R8 Speed, A Ct, B SMG, C CMG, D DIST, I Drift.

## Glyphs zoomed and resolved
- 080 `*LBL8` (pinched-waist 8; subroutine to add vectors, called by GSB8 at
  015/046/064) vs 101 `GTO0` / 105 `*LBL0` (closed slashed zeros, inside the
  angle-normalising subroutine 9).
- 137/138 `6`, `0`: 138 is a closed oval with a slash (0), and 137 is a 6
  with an open top right. Supported by the ×60 n.mi./degree distance
  computation and the published distance 29.20.
- 011/042 `RCLB`, 038 `*LBLB` (B, register B = SMG; key B = set/drift).
- 016/028/146 `STO8`, 044/061/154 `RCL8` (R8 = speed).
- 001 `*LBLa`, 108 `*LBLd`, 122 `*LBLe` lowercase; 156 `SIN⁻¹`.
- Page 105 is a single-column layout, so `pac_listing_crops.py` could not find
  its columns. Page 104's columns were not found either. I read both pages
  from manual crops of the embedded 400 ppi image and checked step-number
  continuity: 056→057 and 112→113 (page break) are continuous, and the last
  step is 173.

## Unresolved steps
None.

## Examples (NAV04.examples)
| Example | PDF page | Inputs | Expected | HP-97 | HP-67 |
|---|---|---|---|---|---|
| Course to steer | 30-31 | 20.5 ENT 0 f A; 45 ENT 124.40 f D; 44.40 ENT 124.10 D f E; R/S; 90 ENT 2 B 6 E; R/S; R/S | 29.20, 133.23, 125.93, 4.00, 7.30 | 5/5 PASS | 5/5 PASS |

All 5 expects PASS on the HP-97 (keyed program and card reload) and on the HP-67.

## Examples not used
- The manual publishes no worked example for the velocity-triangle keys A/B/C
  (instructions page 04-02 only), so those paths are exercised only
  indirectly through GSBA/GSBC inside E.

## Printed only
None (the program prints nothing; every output is left in the display at R/S).
