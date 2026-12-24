# NAV13: Distance by Horizon Angle (Navigation Pac I)

## Sources
- Listing: `pacs/manuals-hp67-97/67-navigation.pdf` L13-01, PDF page 134 (all 108 steps);
  L13-02, PDF page 135, carries only labels / flags / SET STATUS.
- Instructions and examples: manual section 12 (12-01..12-04), PDF pages 72-75.
- Numbering offset: manual section 12 = listing L13. Card picture (PDF p. 72) reads NAV-13A and
  listing header is L13 "DISTANCE BY HORIZON ANGLE": they agree, file named NAV13.

## Card identity (PDF page 72)
- Card ID: NAV-13A. Title: "DISTANCE BY HORIZON ANGLE".
- A: HE   B: H   C: beyond hs→D   D: short hs→D   E: D↑hs→H
- a: →Dhor   b: →Dvis   c: (blank)   d: (blank)   e: H↑hs→D
- Listing label table (L13-02): A HE, B H, C hs→D, D (blank), E D↑hs→H; a →Dhor, b →Dvis, e H↑hs→D.
- Mismatch in the listing comments (L13-01): *LBLC is commented "Short of horizon hs→D" and
  *LBLD "Beyond horizon hs→D". The card picture and the instructions (PDF p. 74: C computes
  distance BEYOND the horizon, D SHORT of it) say the opposite; Example 3 (C, beyond horizon)
  passes with the code at LBL C. The comments are swapped; the code and the card agree.

## Program
- 108 steps. SET STATUS (L13-02): DEG, FIX, n = 2 (`@fix 2`); flags 0-3 off.
- Closed loop: PASS (108 steps).
- Unresolved steps: none.

## Glyphs zoomed
- Step numbers 026 and 028 print as "025"/"029" (degraded digits); continuity 024 EEX, 025 CHS,
  026 4, 027 ÷, 028 CHS, 029 ENT↑ confirmed by position.
- 008, 070, 088, 093 `HMS→` (arrow).
- 011-015 `. 0 1 6 2` and 074-078 `. 0 1 6 2` (dip 0.0162°·√HE).
- 020-026 `2 . 4 6 EEX CHS 4` (2.46E-4).
- 035-040 `. 7 4 7 3 6`.
- 049-053 and 062-066 `1 . 1 4 4`.
- 071 and 081 both `STO4`.
- 086, 091 `GTO0` (slashed zero; *LBL0 at 101).
- 096-099 and 103-106 `6 0 7 6` (ft per n.mi.); 096 checked at 2x (6, not 5).

## Examples
| File | Manual | Inputs | Expected | HP-97 | HP-67 |
|---|---|---|---|---|---|
| NAV13.examples | Ex. 1, PDF p. 74 | 9 A fA | 3.43 | PASS | PASS |
| NAV13.examples | Ex. 2, PDF p. 75 | 16 A 358 B fB | 26.22 | PASS | PASS |
| NAV13.examples | Ex. 3, PDF p. 75 | 20 A 300 B .2654 C; fA; fB | 6.28; 5.12; 24.93 | PASS | PASS |
| NAV13.examples | Ex. 3 cont., PDF p. 75 | 41 ENTER .5418 fE; R/S | 2595.50; 0.43 | PASS | PASS |
| NAV13.ex4.examples | Ex. 4, PDF p. 75 (unit-converted input) | 2015 ENTER 6076 ÷ ENTER 1.1512 E | 44.08 | PASS | PASS |

Total: 8/8 PASS on HP-97 (and reloaded HP-97), 8/8 PASS on HP-67 (7 literal + 1 unit-converted).

### Example 4 (PDF p. 75): manual keystrokes fail as printed
- Text: vessel anchored 2015 FEET from a lighthouse, hs 1°15'.2, keys `2015 ENTER 1.1512 E`, output 44.08 ft.
- Instructions step 5 (PDF p. 74) define the E input as D in n. mi., and the program multiplies by
  6076 (steps 092-100: HMS→ TAN × 6 0 7 6 ×). Keyed literally, the ROM shows `267858.88`
  (= 44.08 × 6076). Negative evidence kept here; the transcription was not changed (6076 at
  096-099 is clear and also appears at 103-106).
- NAV13.ex4.examples keys the documented unit instead (2015 ft converted on the keyboard by
  ÷ 6076) and reproduces 44.08. Open: whether to keep this converted scenario.

## Not exercised
- LBL D (short of horizon, steps 069-086) and its R/S continuation have no published example.
- No PRTX in the program; nothing is print-only.
