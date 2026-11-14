# NAV06 - Almanac Interpolator (Navigation Pac I, program 6)

## Sources
- Listing: pacs/manuals-hp67-97/67-navigation.pdf PDF pages 108-109 (L06-01, L06-02).
- Instructions and examples: PDF pages 42-44 (manual 06-01..06-03); Nautical Almanac
  excerpt (1975 June 18-20) on PDF page 45 (06-04). The example keystrokes already contain
  the almanac values in D.MS.

## Card
- Card ID NAV-06A, title "ALMANAC INTERPOLATOR".
- A GMT; B α1↑α2; (SHA); C δ1↑δ2; D hs→Zn, a; E →hs; Zn.
- a L↑λ; b HE; c MOON?; d SD; e new GMT.

## Program
- 189 steps. SET STATUS: DEG, FIX, n = 1; flag 1 ON, flags 0/2/3 OFF. `@fix 1` used.
- Closed loop (ROM PRINT: PRGM vs transcription): PASS.

## Glyphs resolved by zooming
- All HMS conversions on input (002, 005, 017, 025, 031, 033, 040, 044, 046, 053, 187) show
  the arrow form HMS→; 113 is →HMS.
- 057, 063, 090, 096 RCL8 and 060, 093 STO8 (rounded 8; Hc register). 090 was the least
  clear (could look like RCL3). The data flow supports 8: R8 = sinL·sinδ from 156 ST×8 is added
  to R9.
- 061 and 135 RCLB (flat-left B; corrected hs stored by 118/138 STOB). 121/129 RCLE.
- 139 RCL3 (L stored by 006 STO3).
- 168-170: three ENT↑. 171 3, 173-174 "1 2", 182-183 "6 2" (not 60), 184 ÷.
- 043 *LBLC, 049 STOD, 041 ST+5.
- 055 prints as "PRT" in this listing font. Keyed as PRTX, the only print-x mnemonic.
- There are two `*LBL1`, at 020 and 117. GTO1 at 013 searches forward and finds 020 (the
  moon toggle). GSB1 at 054/088 finds 117. The ROM loop confirmed both labels.

## Register map discrepancy
The printed register map (0 α1, 1 dα/dt, 2 δ1, 3 dδ/dt, 4 SD, 5 L, 6 λ, 7 Zn, 8 Hc, 9 a,
B hs-D-Rn, C HE, E αT, I GMT) does not match the code. The code uses R0 SD, R1 λ, R2 GHA,
R3 L, R4 δ, R5 α1, R6 dα, RA δ1, RD dδ, RE INT(GMT), RI GMT, RB hs, RC HE. R7, R8, R9, C
and I agree with the map. The program was transcribed from the code column only.

## Examples
- PDF p.44 Example 1 (Venus, 38N 32W, HE 10, 1625 GMT). Keys: 38 ENTER 32 f A, 10 f B,
  f C (until 0), 16.25 A, 11.0636 ENTER 26.0642 B, 18.4012 ENTER 18.3924 C, E.
  - Published sextant altitude 66.5327. The ROM gives **66.5326** on both HP-97 and HP-67
    (probe run in scratch). **FAIL in the last digit, so it is not used as an expect.**
    An independent float model of the transcribed code gives hs = 66.890447° =
    66°53'25.6" (66.5326). Changing 62 to 60 would give 66.5333 and break Example 2. Changing
    the constants 3 or 12 in LBL2 moves the result by less than 1e-6. No glyph reading
    explains 66.5327. It looks like a rounding difference in the manual.
  - R/S azimuth 142.5104: PASS on HP-97 and HP-67 (both before and after the card round trip).
- PDF p.44 Example 2 (1650, f E then E): 69.2243 PASS, R/S 156.9574 PASS on both models.
  This confirms the 62 divisor (60 would give 69.2249).
- f C in Example 1: the manual says "repeat until 0.00". The scenario uses `clearflag 1`
  and one f C, so the result does not depend on the card's flag-1 status. The displayed 0
  is not checked: the listing status is FIX 1, but the manual shows 0.00.
- Moon path (flag 1 clear, f D semidiameter) and D (hs→Zn, a) have no published example,
  so they are not exercised.

## Printed only, not checked
- LBLD prints Zn (055 PRTX) before it leaves a in the display. There is no published D example.

## Unresolved steps
None.
