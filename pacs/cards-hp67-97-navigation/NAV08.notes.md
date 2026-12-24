# NAV08: Star Line of Position (Navigation Pac I, program 8, 7 cards)

## Sources (pacs/manuals-hp67-97/67-navigation.pdf)
- Card pictures and description: PDF p.50 (manual 08-01).
- User instructions: PDF p.51 (08-02). Example (Deneb sight): PDF p.52 (08-03). Plot: PDF p.53 (08-04).
- Main program listing: PDF p.112-113 (L08-01, L08-02). Register map is on p.112. Labels, flags and SET STATUS are on p.113.
- STAR DATA listings: PDF p.114-125 (L08-03..L08-14). There are two pages per card, in order STAR DATA 1..6.
- Appendix 1 "contents of the six star cards" (1969 position, STO D dec, STO E SHA): PDF p.85 (A1-01).

## Cards (PDF p.50)
On every card, the upper (gold) row is the f-shifted keys a-e and the lower (white) row is A-E.
- NAV-08A1 "STAR LINE OF POSITION" -> `NAV08.transcription`. Keys: a `L↑λ`, b `HE`; A `Y↑M↑D`, B `GMT→Zn,Hc`, C `hs→a`. c-e and D, E are blank. The listing label block (L08-02) says the same.
- NAV-08A2 "STAR DATA 1" -> `NAV08-SD1.transcription`. a Acamar 7, b Achernar 5, c Acrux 30, d Adhara, e Aldebaran 10; A Alioth 32, B Alkaid 34, C Al Na'ir, D Alnilam, E Alphard 25.
- NAV-08A3 "STAR DATA 2" -> `NAV08-SD2`. a Alphecca 41, b Alpheratz 1, c Altair 51, d Ankaa, e Antares 42; A Arcturus 37, B Atria, C Avior, D Bellatrix, E Betelgeuse 16.
- NAV-08A4 "STAR DATA 3" -> `NAV08-SD3`. a Canopus 17, b Capella 12, c Deneb 53, d Denebola 28, e Diphda 4; A Dubhe 27, B Elnath, C Eltanin, D Enif 54, E Fomalhaut 56.
- NAV-08A5 "STAR DATA 4" -> `NAV08-SD4`. a Gacrux, b Gienah 29, c Hadar, d Hamal 6, e Kaus Australis; A Kochab 40, B Markab, C Menkar 8, D Menkent, E Miaplacidus 24.
- NAV-08A6 "STAR DATA 5" -> `NAV08-SD5`. a Mirfak 9, b Nunki 50, c Peacock 52, d Polaris 0, e Pollux 21; A Procyon 20, B Rasalhague 46, C Regulus 26, D Rigel 11, E Rigil Kent 38.
- NAV-08A7 "STAR DATA 6" -> `NAV08-SD6`. a Sabik, b Schedar 3, c Shaula 45, d Sirius 18, e Spica 33; A Suhail 23, B Vega 49, C Zubenelgenubi. D and E are blank.
- The listing label/SET STATUS blocks of the STAR DATA pages are blank, so the SD files have no `@fix`.

## Main program (NAV08.transcription)
- 219 steps. Closed-loop ROM print check: PASS.
- SET STATUS (L08-02): DEG, FIX, n=1, flags 0-3 off. The file uses `@fix 1`.
- Register map (L08-01): 1 λ, 2 GHA★, 3 L, 4 δ, 5 YEAR, 6 DAY, 7 Zn, 8 Hc, 9 a; A 365.25, B HE, C 360, D δ69, E α69. S0-S9 are unused.
- Labels: A (date, 001), a (L↑λ, 120), B (GMT, 127), C (hs, 176), 1 (decode proper motion, 205), 2 (×years, 213), b (HE, 217).
- Glyphs zoomed / resolved:
  - 002 STO6 and 035 RCL6. The final glyph is a broken "6": the top stroke starts right of the left side, which an "E" does not do. The step comments say "Store Day" and "Add fractional year", and the register map has 6 = DAY. Register E holds the star's SHA from the STAR DATA card. STOE at 002 would destroy it, and RCLE ÷ 365.25 would make no sense.
  - 016 X>Y?; 022 "+"; 015 "3".
  - 064 and 104 "8" (two closed loops); 107 "0" (slashed). The constants are .8 at 063-064 and 103-104.
  - 080 "3" (9 3 = 93, used with GSB1).
  - 132 "0" (slashed). **135 read as "0"** (the constant 15.04107, the sidereal rate in °/h).
    - The glyph is faint and looks like an open "Ɛ". This print family also produces that shape for a broken "6".
    - At 12× it shows a diagonal stroke from the upper right toward the middle left, plus ink at the upper right. That is the slash and right side of a slashed zero. The clean 6 at step 200 has no upper-right ink.
    - 15.04107 is the astronomically correct constant. 15.04167 would not be.
    - Negative test (scratch only): with 135 = 6, the example gives Hc 20.1832 instead of the published 20.1843. With 0 it gives 20.1843.
  - 158 SIN⁻¹, 187 TAN⁻¹, 191 √X. 121/124/128/178 HMS→ (arrow), 172 →HMS.
  - 193-194 "6 2" (÷62, the combined refraction + dip in arcmin → deg). 200-201 "6 0".
  - 217 *LBLb (lowercase b).
- Unresolved steps: none.

## STAR DATA cards (NAV08-SD1..6)
Structure, identical on all six cards: `*LBLx`, the SHA digits, `STOE`, the dec digits, [`CHS`], `GTO1`. The last star falls through into `*LBL1 STOD RTN`.
The values are encoded: E = SHA + 360·k (k is the RA proper-motion code), and D = dec + 360·k'. The main program decodes them with LBL1 (INT(x/360)) and uses them through sin/cos/tan. Trailing zeros are sometimes omitted (e.g. Alkaid 153.42, Hadar 149.595, Gacrux -56.94).
Step-number continuity was checked at every label: all the LBL step numbers and totals match the listing.

| File | Card | Steps | Closed loop |
|---|---|---|---|
| NAV08-SD1 | NAV-08A2 | 182 | PASS |
| NAV08-SD2 | NAV-08A3 | 189 | PASS |
| NAV08-SD3 | NAV-08A4 | 179 | PASS |
| NAV08-SD4 | NAV-08A5 | 180 | PASS |
| NAV08-SD5 | NAV-08A6 | 187 | PASS |
| NAV08-SD6 | NAV-08A7 | 146 | PASS |

### Glyphs zoomed / resolved
- SD1 008 "8", 035 "3" (no upper-left stroke; compare the "5" at 030), 055 "5".
- SD2 025/027 "0" (slashed; Alpheratz 358.3050). Altair E is keyed `1017.3175 CHS STOE`.
- SD4 118 "0" (Markab dec 15.0381). It is very faint. There are diagonal fragments of a slash, unlike the horizontal waist of the "8" at 120. Appendix 1 agrees.
- SD5 003 "0" (Mirfak 309.475). It has ink at the upper right, which is absent from the clean "6" at 048. 033 "3" (same shape as 032). 050 "8". 136 "9" (clear closed upper loop). 177 "0".
- SD5 Mirfak entry (steps 001-019) is printed as `3 0 9 . 4 7 5 STO3 CLRG STOE 4 9 . 7 5 2 2 GTO1`.
  - The extra STO3 and CLRG are clearly printed (CLRG uses the same G glyph as GTO1). They are transcribed as printed.
  - In effect, Mirfak clears all registers before storing E and D. This is harmless only because the instructions select the star before keying the position and date.
- SD6 003 "0" (bold slashed zero, Sabik 102.8508). 042 is a clear `CHS`.

### Cross-check against Appendix 1 (PDF p.85)
All 58 stars were compared. 54 agree digit for digit (allowing for omitted trailing zeros). **Four disagree.** The transcription follows the listing scan in all four. The ROM-observed values are from scratch runs:
| Star | Card/step | Listing (ROM observed) | Appendix 1 |
|---|---|---|---|
| Achernar | SD1 b, D, step 035 | D = -57.3939 | -57.3959 |
| Nunki | SD5 b, D, step 033 | D = -26.3369 | -26.3969 |
| Regulus | SD5 C, E, step 136 | E = 208.3192 | 208.3142 |
| Shaula | SD6 c, E, steps 039-047 | `9 7 . CHS 1 2 4 6 STOE`: E = -97.1246 (CHS during digit entry continues the entry) | +97.1246 |

- In the three digit disagreements, the listing glyph is clear at zoom, so it is not a reading problem.
- The Shaula sign changes the computed GHA, so a Shaula sight with the card as printed would almost certainly be wrong. No published example uses these stars, so which source is right cannot be decided from the manual.

## Examples
### NAV08.examples (main program): PDF p.52 Deneb sight. Inputs:
- 35.5305 ENTER 141.4636 CHS f a; 65 f b; 1977 ENTER 2 ENTER 10 A; 8.20 B; 20.25 C.

The STAR DATA 3 / f c step is replaced by `store D 45.1689`, `store E 49.9067`. These are the Appendix 1 Deneb values, and they are identical to NAV08-SD3 steps 039-053.

Checked:
- `360.0` after A (instruction table output "360", PDF p.51).
- Hc `20.1843` (display after B).
- Zn `311.8`: printed by PRTX, and also checked by `fix 1` + `recall 7`, since R7 = Zn per the register map.
- a `4.1` after C.

Results: HP-97 4/4 PASS, HP-97 reload from the ROM-written card 4/4 PASS, HP-67 reload 4/4 PASS.

- Printed only: Zn 311.8 (PRTX at 169) and Hc 20.1843 (PRTX at 174). Both are covered above through the display and R7.
- Instruction step 4 says f b outputs "DIP, deg.", but the program (217-219) only stores HE and returns. No dip value is published, so nothing is checked there.

### NAV08-SD1..6.examples (star data cards)
- Each star key is pressed in FIX 4. The scenario expects the Appendix 1 STO D value in the display, then `recall E` and expects the STO E value.
- SD3 also checks the published display `45.17` after f c (Deneb, PDF p.52 "ignore display", in the power-on FIX 2).
- Values that disagree with Appendix 1 (table above) are not expected. They are listed as comments in the files.

| File | Checks | HP-97 | HP-97 reload | HP-67 reload |
|---|---|---|---|---|
| SD1 | 19 | 19/19 PASS | 19/19 PASS | 19/19 PASS |
| SD2 | 20 | 20/20 PASS | 20/20 PASS | 20/20 PASS |
| SD3 | 21 | 21/21 PASS | 21/21 PASS | 21/21 PASS |
| SD4 | 20 | 20/20 PASS | 20/20 PASS | 20/20 PASS |
| SD5 | 18 | 18/18 PASS | 18/18 PASS | 18/18 PASS |
| SD6 | 15 | 15/15 PASS | 15/15 PASS | 15/15 PASS |

## How the cards interact
1. Power on (or CLRG). Load a STAR DATA program card, NAV-08A2..A7. All six have more than 112 steps (146-189), so each uses both card sides.
2. Press the star's key, unshifted or f-shifted as printed on the card. The label stores the encoded SHA in E, then goes to LBL1, which does STO D. It returns with D displayed: Deneb shows 45.17 in the default FIX 2. Mirfak also does STO3 and CLRG first.
3. Load the NAV-08A1 program card. This replaces program memory and keeps registers D and E. The main program never writes D or E. It sets A = 365.25 and C = 360 itself (in LBL A) and B through f b.
4. Run the main program: L ENTER λ f a, HE f b, Y ENTER M ENTER D A, GMT B, hs C.
5. A real chain test: compile `NAV08-SD3.transcription` and run `key c` (expect 45.17 in FIX 2). Then swap in the NAV08 card with the verification-only `card` scenario command, which keeps the registers. Then run the rest of `NAV08.examples` without the two `store` lines.
6. Order matters. The star must be selected before keying position and date: Mirfak's CLRG would otherwise wipe R1/R3/R5/R6. The data cards also overwrite no main-program registers other than D, E (and R3 for Mirfak).

## Open points
- Two-card chain (STAR DATA n then NAV08) as described above. The card-swap command is for card-chain tests only.
- Decide how to handle the four Appendix 1 disagreements (Achernar, Nunki, Regulus, Shaula). This is especially important for the Shaula `CHS` placement, which makes the card store E = -97.1246.
