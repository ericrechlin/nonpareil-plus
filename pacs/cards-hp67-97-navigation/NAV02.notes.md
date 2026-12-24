# NAV02 - Great Circle and Rhumb Line Navigation (Navigation Pac I, program 2)

## Sources
- Manual: `pacs/manuals-hp67-97/67-navigation.pdf`
- Listing: PDF pages 100-101 (L02-01, L02-02), HP-97 printer output, 224 steps.
- Instructions/examples: PDF pages 12-21 (manual 02-01 .. 02-10).

## Card identity (picture on PDF page 12, zoomed at 400 ppi)
- Card ID: **NAV-02A** (file ID NAV02)
- Title: GREAT CIRCLE AND RHUMB LINE NAVIGATION
- A: `L2 ↑ λ2`, B: `→D, Hi`, C: `Δλ`, D: `→LIST`, E: (blank)
- a: `L1 ↑ λ1`; b-e blank. Same labels in the LABELS box of L02-02.

## Program facts
- 224 steps (full memory). Closed-loop ROM print check: **PASS**.
- SET STATUS (L02-02): DEG, FIX, n = 4 (`@fix 4`). FLAGS box shows flag 0 ON, flags 1-3 OFF.
  There is no flag directive in the harness; see "Flag 0" below.
- Registers (L02-01): R0 L1, R1 λ1, R2 L2, R3 λ2, R4 D/60, R5 Hi, R6 Δλ, R8 λi, R9 Li,
  RA λi-1, RB Li-1, RC λi-1 (-λi), RD used, RE λ2-λ1, I loop count.

## Glyphs zoomed and resolved
- 001 `*LBLa`, 035 `GSBc`, 056/164 `GSBd`, 102 `GSBe`, 127 `*LBLd`, 132 `*LBLe`, 188 `*LBLc`:
  lowercase letters, clear at 2x zoom.
- 059 `GTO0`, 062 `*LBL0`, 088 `GSB0`, 099 `*LBL0`, 160 `GTO0`, 163 `*LBL0`: slashed zeros.
  Three `*LBL0` really are printed. HP-67/97 label search runs forward from the current step,
  so 059 reaches 062, 088 reaches 099 and 160 reaches 163; this matches the comments
  ("Print Hi" at 062, "compute and print C, D, Lnext, λnext" at 099).
- 090 `RCL8` (not RCL6): final glyph has a closed top, compared side by side with 074 RCL6,
  100 STO8, 109 RCL8, 136 RCL8. Data flow agrees (STOA = λi-1 before incrementing).
- 104 / 134 `SPC`: the P is printed like F ("SFC"); SPC is the only valid mnemonic.
- 119 `*LBL9` (comment "increment longitude"; called by 086/092 GSB9).
- 171 `GSB5` (B printed like 6).
- 177 `RCL9` (not RCL5): closed top loop like 148/173 RCL9, unlike the flat-topped 5 in 192 GTO5.
  Data flow: 177-179 = L i - L i-1.
- 178 / 213 `RCLB`, 203 / 218 `RCLA` (previous point on the great circle; formula is consistent).
- 182 `X≠0?`, 185 `X=0?` (slashed zero).
- Step 112 `*LBL5` is the only LBL5; 064/171 GSB5 and 192 GTO5 reach it.
- No unresolved steps.

## Flag 0
SET STATUS exactly as printed on L02-02: FLAGS 0 ON, 1 OFF, 2 OFF, 3 OFF; TRIG DEG; DISP FIX, n = 4.
Flag 0 ON is HP-97 print mode (113 `F0? PRTX`, 115 `F0? RTN`). Every scenario starts with
`clearflag 0`, so each output stops at 117 `R/S` with the value in the display and the
scenario presses R/S between outputs, checking every published value with `expect`.
The print path (PRTX, SPC) is therefore not exercised by these checks.

## Examples (all published numeric outputs, each one checked)
`NAV02.examples` (one scenario, 104 expects):
1. PDF page 13 (02-02) Los Angeles 33.45 N 118.15 W -> Honolulu 21.18 N 157.52 W, Δλ 10:
   B 2220.4104, 260.7546; D list of 18 values (33.4500 ... 157.5200). PASS.
2. PDF pages 15-16 (02-04/05) Bermuda 32.23 / 64.41 -> Horta 38.32 / 28.38, Δλ -5:
   B 1788.1514, 67.8537; D list of 34 values (32.2300 ... 28.3800, incl. last leg 89. / 49.). PASS.
3. PDF page 18 (02-07) Tokyo 35.40 / -139.45 -> Coos Bay 43.22 / 124.13, Δλ -20:
   B 4213.6169, 50.1964; D list of 22 values incl. dateline crossing -179.4500 -> 160.1500. PASS.
4. PDF page 20 (02-09) Atico -16.14 / 73.37 -> San Antonio -33.35 / 71.38, Δλ -.24:
   B 1046.5098, 174.4801; D list of 22 values (-16.1400 ... 71.3800). PASS.

Results: HP-97 (direct and after ROM-written card reload) 104/104 PASS, HP-67 104/104 PASS.

`NAV02.rhumb.examples` (Atico single rhumb line, page 20, 8 expects), exact published
keystrokes `RCL E →HMS C D` (`recall E`, `press 32,74/16,35`, `key C`, `key D`):
B 1046.5098, 174.4801, then -16.1400, 73.3700, 174., 1047., -33.3500, 71.3800.
HP-97 8/8 PASS (direct and after card reload), HP-67 8/8 PASS.
History: before `press` existed, a stand-in `recall E`, `store 6`, `key D` also passed 8/8.
Negative evidence (kept): keying the hand-derived increment -1.59 (D.MS) through C instead gives
R6 = -1.983333333 versus RE = -1.983333340 (both read from the ROM in FIX 9), and the run
FAILS at the second point: observed -33.3460, expected -33.3500 (first four values pass).
This is an input-precision artifact of that substitute, not a transcription issue.

`NAV02.nav01.examples` (NAV01 Example 1, PDF page 11, manual 01-02): keystrokes
33.40 ENTER 120.10 f A, 21.16 ENTER 157.50 A, B. Published 2124.6341 (distance) and
259.3521 (initial course). HP-97 2/2 PASS (direct and after card reload), HP-67 2/2 PASS.
So NAV01's 2124.6341 is the NAV02 result for NAV01's own Los Angeles coordinates
(33.40/120.10, 21.16/157.50); it differs from 2220.4104 on page 13 only because NAV02's
example uses different coordinates (33.45/118.15, 21.18/157.52). No conflict.

## Not checked
- Printed-only formatting (SPC lines, `***` printing) is not exercised because F0 is clear.
- Highest-latitude keystroke recipe (RCL0 COS, RCL5 SIN, × COS⁻¹ -> Lmax, page 13):
  manual keystrokes only, no published value.

## Open points
- Card must carry the manual SET STATUS (flag 0 ON, DEG, FIX 4); scenarios clear flag 0 themselves.
