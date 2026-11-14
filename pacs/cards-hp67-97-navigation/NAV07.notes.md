# NAV07 - Sun Line of Position (Navigation Pac I, program 7)

## Sources
- Listing: pacs/manuals-hp67-97/67-navigation.pdf PDF pages 110-111 (L07-01, L07-02).
- Instructions: PDF pages 46-47 (manual 07-01, 07-02). Example: PDF page 47. Plot: PDF page 48.
  PDF page 49 is a blank notes page.

## Card
- Card ID NAV-07A, title "SUN LINE OF POSITION".
- A Y↑M↑D; B GMT→Zn, Hc; C (blank); D lower-limb hs→a; E upper-limb hs→a.
- a L↑λ; b HE; c, d, e blank.

## Program
- 220 steps. SET STATUS: DEG, FIX, n = 1; flags 0-3 OFF. `@fix 1` used.
- Closed loop (ROM PRINT: PRGM vs transcription): PASS.

## Glyphs resolved by zooming
- Register B at 013, 018, 027, 044, 092, 110 and 115: the glyph has a closed top-right and a
  straight left edge. RCL6 at 030 and 083 has an open top-right. 092 and 110 were zoomed
  separately. Register B is the "YR, Ω" register from the map.
- Constants: 005-008 "3 0 5 6" then %; 031-036 "3 6 5 . 2 5"; 041-042 "2 0"; 048-052
  "5 0 9 4 1"; 058-060 "8 9 6"; 064-066 "3 6 0"; 079-080 "1 5"; 087-091 "1 1 8 . 1";
  093-095 "9 6 8"; 099-100 ". 2"; 102-105 "9 . 5 8"; 111-113 "4 2 7"; 118-123 "8 5 3 1 . 5";
  164-166 "1 8 0"; 184 3; 186-187 "1 2"; 195-196 "6 2"; 202-203 "6 0"; 206-207 "3 6"; 210 3.
- Input conversions 071, 074, 078 and 180 are HMS→ (arrow); 174 is →HMS.
- 016 X>Y?, 025 X=Y?, 063 ST-6, 068 ST×6, 143 ST+2. 154, 157 and 160 are X⇄I.
- 181-183: three ENT↑. Step 198 (+) has its step number printed so that it looks like "199".

## Examples
- PDF p.47 Example: June 19 1975, 38N 32W, HE 10 ft, GMT 16.2351, hs 58.06 (lower limb, D).
  - After A: 360.0. This value is from the step-4 output column on PDF p.46. PASS.
  - After B: Hc 57.5007 in the display. PASS.
  - D: -28.0 (28 miles toward). PASS.
  - Zn 252.9 is printed only (PRTX at 170). Because D leaves DSP1 set, `recall 7` shows R7 = Zn
    as 252.9. PASS.
  - All checks pass on HP-97 and on HP-67 after the ROM-written card is reloaded.

## Printed only, not checked
- Hc is also printed (175 PRTX). The same value stays in the display and is checked.

## Not exercised
- E (upper limb, SF2): no published example.

## Unresolved steps
None.
