# NAV12: Radar Plotting Closest Point of Approach (Navigation Pac I)

## Sources
- Listing: `pacs/manuals-hp67-97/67-navigation.pdf` L12-01/L12-02, PDF pages 132-133.
- Instructions and examples: manual section 13 (13-01..13-03), PDF pages 76-78 (79 is a blank Notes page).
- Note the numbering offset: listing L12 = manual section 13. The card picture and the
  listing header agree on 12 (card NAV-12A, listing "L12 RADAR PLOTTING CLOSEST POINT OF APPROACH").

## Card identity (PDF page 76)
- Card ID: NAV-12A. Title: "RADAR PLOTTING / CLOSEST POINT OF APPROACH".
- A: t2↑B2↑R2→CPA;B   B: (←His C)   C: (←His S)   D: tCPA   E: RIGHT TURN
- a: t1↑B1↑R1   b: C↑S   c: MISS DIST.   d: TARGET?   e: LEFT TURN
- Listing label table (L12-02) agrees: A t2↑B2↑R2, B → HIS Course, C → HIS speed, D tCPA,
  E right turn; a t1↑B1↑R1, b course↑speed, c MISS DIST, d TARGET?, e left turn.
  Flags: 1 TARGET, 2 first time.

## Program
- 212 steps. SET STATUS (L12-02): DEG, FIX, n = 0 (`@fix 0`); flags 0-3 off.
- Closed loop (`pac_transcription.py check`): PASS (212 steps, ROM PRINT: PRGM equals transcription).
- Unresolved steps: none.

## Glyphs zoomed
- 012 `F1?`: print damaged (looks like "E17"); comment "IF flag 1 / THEN GTO 1", zoom shows F1?.
- 024, 027, 042, 066, 072 `RCL8`/`STO8`: register 8 = D2. 066 has a broken 8 (could be read as 9
  at 1x); 2x zoom shows lower-left stroke present; data flow D2·cos(θ-φ2) → rCPA (STO0) needs D2.
- 070 `STO0`, 085 `RCL0` (slashed zero; rCPA compared with MISS DIST in A, comment at 086).
- 101 `RCLB`, 102 `RCLC` (own course, speed from b).
- 116 `GSBB` (prints like "G9BB"); 121 and 127 `GSB0` (target *LBL0 at 131).
- 034, 132 `HMS→` (arrow), 211 `→HMS`.
- 145-146 and 163-164 are `8`,`0` (180); 106-108, 177-179 `3 6 0`.
- 155, 175 `SIN⁻¹`; 191 `X⇄Y`.

## Examples (np-stamp-card: HP-97, ROM-written card reloaded into HP-97 and HP-67)
| File | Manual | Inputs | Expected | HP-97 | HP-67 |
|---|---|---|---|---|---|
| NAV12.examples | Ex. 1, PDF p. 77 | C 0, S 24, MD 1.5; 22.52/26/14.4 fA; 23/25/11.9 A | CPA 1.2; R/S 301.; D 23.3744; (B) 23.08 E 2.; 23.08 fE 346. | 5/5 PASS | 5/5 PASS |
| NAV12.ex2.examples | Ex. 2, PDF p. 78 | C 30, S 15, MD 1; 15.30/40/30 fA; 15.35/38/29 A | 21.2; D 16.4406; (B) 15.45 E 320. | 3/3 PASS | 3/3 PASS |
| NAV12.ex3.examples | Ex. 3, PDF p. 78 | C 0, S 17, MD 5; two targets via fD | fD 1.; fD 2.; fD 1.; A 11.8; R/S 318.; D 19.1149; fD 2.; A 25.4; R/S 70.; D 19.0126 | 10/10 PASS | 10/10 PASS |

Total: 18/18 PASS on HP-97 (and on the reloaded HP-97), 18/18 PASS on HP-67.

### Deviation from the manual keystrokes (Examples 1 and 2): `B` pressed before `E`/`fE`
- LBL E / LBL e (steps 119-130, subroutine LBL1 157-185) read his course and his speed from
  registers D and E (steps 167 RCLD, 171 RCLE). Only LBL B stores them (104 STOE, 112 STOD).
  The manual keystrokes for Examples 1 and 2 go from D straight to E/fE without B.
- Negative evidence, manual keystrokes keyed literally (fresh calculator, D=E=0):
  Example 1 `23.08 E` shows `33.` (published 2); Example 2 `15.45 E` shows `36.`
  (published 320). The harness stops at the first failure, so Example 1 fE was not reached.
- With `B` (instruction step 7, "optional", output not published for these examples) pressed
  first, all published values match. The transcription was not changed. 167 `RCLD` and 171
  `RCLE` are clear in the scan (2x zoom). The examples files comment on this.
  Open: either accept this keystroke addition or flag the manual's example as incomplete.

## Values not checked
- Example 1 blinking "1." after A: shown only by PSE (steps 086-091) before the stop at 093; the
  stopped display (1.2) is checked instead.
- The program has no PRTX; nothing is print-only.
- Example 3 "0 or 1" for the first fD: on a fresh calculator (flag 1 clear) the first fD shows 1.,
  which is checked.
