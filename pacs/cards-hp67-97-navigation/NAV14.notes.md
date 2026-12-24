# NAV14: Beating to Windward (Navigation Pac I)

## Sources
- Listing: `pacs/manuals-hp67-97/67-navigation.pdf` L14-01/L14-02, PDF pages 136-137.
- Instructions and examples: manual section 14 (14-01..14-05), PDF pages 80-84.
- Card picture (PDF p. 80) NAV-14A and listing header L14 "BEATING TO WINDWARD" agree.

## Card identity (PDF page 80)
- Card ID: NAV-14A. Title: "BEATING TO WINDWARD".
- A: Sa↑S↑Wa↑i   B: PORT Cc↑V↑D→Wm   C: STBD Cc↑V↑D→Wm   D: St↑Dr   E: Cm↑D
- a-d: blank   e: Δt→Cm,D
- Listing label table (L14-02): A Sa↑S↑Wa↑i, B PORT, C STBD, D St↑D, E Cm↑D, e Δt→Cm,D.

## Program
- 223 steps. SET STATUS (L14-02): DEG, FIX, n = 2 (`@fix 2`); flags 0-3 off.
- Closed loop: PASS (223 steps).
- Unresolved steps: none.
- Two `*LBL0` (069 and 126): GSB0 at 056/064 finds 069; GTO0 at 124 searches forward and finds
  126. As printed; behaviour confirmed by the examples.

## Glyphs zoomed
- 006 `STO8`, 030/038/046/102/136 `RCL8` (register 8 = S; 102/136 feed LBL8 as boat speed).
- 071, 129 `STO0`; 159, 174, 203 `RCL0` (slashed zeros).
- 124 `GTO0`: checked on a 400 ppi crop, identical glyph to `*LBL0` at 126 (not GTO8).
  Comment "Wait for new dev"; loop 121-125 is *LBL7 PSE F3? GTO0 GTO7.
- 097 `STOI` (drift → register I), 099 `STO4` (set).
- 050 `COS⁻¹`; 148, 187, 196, 206 `P⇄S`; 170, 191 `→HMS`; 197 `HMS→`.
- 077, 078 both `+`; 113 `F1?`; 119 `CF3`.

## Examples
Keystrokes are published only for the 0800 column (PDF p. 83); columns 0830, 0910 and 0955
come from the handwritten worked table (PDF p. 82), keyed with the same pattern.

| File | Manual | Expected (displayed) | HP-97 | HP-67 |
|---|---|---|---|---|
| NAV14.examples | p. 83, column 0800 | A 47.4; B 18.6; D,0 325.7; E 0.5826; fE 357.0 | 5/5 PASS | 5/5 PASS |
| NAV14.col2.examples | p. 82, column 0830 | 47.4; 357.6; 298.1; 0.4819; 307.2 | 5/5 PASS | 5/5 PASS |
| NAV14.col3.examples | p. 82, column 0910 (starboard, C) | 47.9; 357.9; 50.2; 0.4942; 325.1 | 5/5 PASS | 5/5 PASS |
| NAV14.col4.examples | p. 82, column 0955 | 47.9; 358.1; 307.3; 0.0122; 307.4 | 5/5 PASS | 5/5 PASS |

Total: 20/20 PASS on HP-97 (and reloaded HP-97), 20/20 PASS on HP-67.

Column 0956:22 not used: its inputs repeat column 0955's wind data, but the table gives Wt 47.1
(0955 gives 47.9 for the same inputs) and several "~0" outputs. It looks like a handwriting
inconsistency and cannot be checked exactly.

### Harness timing
- After D, the program prints SMG/CMG/true course, then loops PSE / F3? / GTO0 / GTO7 (steps
  121-125) until a digit (the new deviation) is keyed. The digit must arrive inside the PSE;
  arriving while the program is between PSEs (e.g. during the GTO7 label search) halts it or is
  missed, and the display stays 331.2.
- The harness has no "wait until pause" command, so the `wait` before `input 0` was chosen by
  sweep: 0800 and 0830/0910 use 3800000 ticks, 0955 uses 4600000. Nearby values fail on some of
  the three runs (for example 0800 fails at 3825000 and 4650000). These are emulator-timing
  dependent; a harness feature to key a digit at the next PSE would make them robust.

## Printed only, not checked by this harness (column 0800, p. 83)
11.71 (MW), 5.44 (SMG), 87.5 (CMG), 331.2 (true course next tack, flashing), 342.2 (Cc next tack),
3.24 (SMG next tack), 4.96 (distance along lay line), 1.3156 (time to mark), 5.30 (distance to
lay line), 4.22 (distance from mark). Similarly the printed rows of the other table columns.
