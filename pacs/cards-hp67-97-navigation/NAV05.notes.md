# NAV05: Star Sight Planner (Navigation Pac I, program 5)

## Sources (pacs/manuals-hp67-97/67-navigation.pdf)
- Card pictures and description: PDF p.32 (manual 05-01).
- Star chart fold-out: PDF p.33-34; star table (No., name, SHA, dec): PDF p.35; pronunciation table: PDF p.36 (05-03).
- User instructions: PDF p.37-38 (05-04, 05-05). Example 1: PDF p.38-40 (05-05..05-07). Example 2: PDF p.40 (keystrokes "left for the reader", no outputs).
- Listing: PDF p.106-107 (L05-01, L05-02), HP-97 printer output; register map with contents on p.106.
- Star data encoding and register dump: Appendix 3 "Star Finder Data", PDF p.88 (A3-02).
- Appendix 1 (PDF p.85, A1-01): contents of the six star cards (dec STO D, SHA STO E, 1969 position), for the Star Sight Reduction program. Not related to NAV-05A2.

## Cards
Two cards (PDF p.32):
- NAV-05A1 "STAR SIGHT PLANNER": program card. A `L↑λ`, B `Y↑M↑D`, C `GMT→LIST`, D `Dawn Y↑M↑D→t.LIST`, E `Dusk Y↑M↑D→t.LIST`; f-a `Print?`; b-e blank. Listing label block: A L↑λ, B DATE, C GMT→LIST, D DAWN, E DUSK, a PRINT?.
- NAV-05A2: the "Star Data Card" of instruction step 1 (PDF p.37). It is a DATA card. It has no key labels. It is printed with the 42 star names it holds: 0 Polaris ... 56 Fomalhaut.
  Its register contents are published twice. The typeset register map on L05-01 (PDF p.106) is fully legible. The HP-97 dot-matrix dump in Appendix 3 (PDF p.88) is also given, and it is called the "Star Finder Data card" there.
  The values are transcribed in `NAV05.stardata.txt`. No data card was built.

## Program
- 224 steps (full memory). Closed-loop ROM print check: PASS.
- SET STATUS (L05-02): DEG, FIX, n=1, flags 0-3 off. Transcription uses `@fix 1`.
- Labels: a, 0 (three times: 008, 086, 202, reached by forward label search from 004, 053, 200), A, B, E, D, C, 7, e, 5, b.

## Glyphs zoomed / resolved
- 004/053 GTO0, 008/086/202 *LBL0, 200 GSB0: slashed zero, distinct from 6 (open top) and 8. The duplicate LBL0 is intentional. The HP-67 searches forward, so GTO0 at 053 lands on 086 and GSB0 at 200 lands on 202.
- 013, 016, 114 HMS→ (arrow head, not +). 110 and 208 →HMS.
- 035 RCL4, 039 RCL5. A pixel dump of 035 matches the "4" at step 040 exactly. 039 has no lower-left stroke, so it is "5", not "E". By data flow, RCLI (month) and RCLE (year) would be the "natural" leap-year code. The scan clearly prints RCL4/RCL5, which read star-data registers 4 and 5. Kept as printed.
  Negative test (scratch only): with RCLI/RCLE, Example 1 gives Hc 19.19 for Deneb instead of the published 19.24. The as-printed RCL4/RCL5 reproduces 19.24. So the manual's outputs were produced with the printed program.
- 054 "6" (sun altitude -6°, civil twilight, as the text says); 059 "0" (slashed); 063/065 "3" (23.3, the obliquity constant). The pixel dumps show the flat-top "3" with no upper-left stroke.
- 101 CF3 (not CF2).
- 192 "8" (1 8 0 +). The pixel dump shows a full lower-left stroke, which a "9" in this font lacks (compared with the 9 in step number 189). Polaris Zn 360.0 is consistent with 180.
  Negative test: with 9, Deneb Zn is 57.5 instead of the published 47.5.
- 219 "8" (1 8 ×). The upper loop's right side is solid for 2 rows and then faint. The clean 6 glyphs (steps 026, 054, 160) have no ink there at all, so the image supports 8.
  The data flow agrees: the Appendix 3 encoding uses /18 and /540 = 18·30. All 42 star registers decode with ×18 to the correct star numbers, declinations and SHAs from the p.35 table.
  Negative test: with 6, the first star shown is 50 instead of 53.
- 125/128 RCLi (lowercase, indirect), 134 DSZI, 152/155 RCLI, 087/182/185/187/196 X⇄I.
- Unresolved steps: none.

## Register map (L05-01)
0 L; 1-9, S0-S9, A, B star data (2 stars each); C λ, then GHA♈-λ; D working (star #); E GHA♈-λ list; I index.
The program reads S0-S9 through RCLi with I = 10..19. The loop runs I = 21 (B) down to 1, fraction-part star first.
Register 0 is overwritten by A (latitude).

## Examples
`NAV05.examples` covers Example 1 (PDF p.38-40): Azores 38 N, 32 W ("38 ENTER 32 A" as published), then 1975 ENTER 6 ENTER 19 E. It runs in no-print mode (f a shows 0), so the program halts after each list value.

Explicit start state: `clearflag 0-3`, `fix 1`, `key DEG`. This matches the manual SET STATUS.

Star data:
- S0-S9 are keyed with P⇄S (`press 31,42/16,-51`), `store 0-9`, P⇄S. Registers 0-9, A and B are then keyed (values from NAV05.stardata.txt).
- Then `key WRITE` + `data write`. The ROM writes the PRIMARY bank to card side 1 and then prompts `Crd` for side 2 (the secondary bank). The harness has a single data-card side file (`data write` is allowed once), so side 2 cannot be written. The prompt is cancelled with CLX.
- The primary bank is cleared with CLRG (`press 31,43/16,-53`) and checked to be 0. Then `data read`; the ROM prompts `Crd` for side 2 again, which is cancelled with CLX.
- Spot checks confirm the primary bank came back from the card and the keyed secondary bank is intact.
- An earlier attempt cleared both banks before reading. It failed because side 2 was never written: after the read, the secondary bank stays 0.
- So the run uses primary registers read back from a real ROM-written data card side, plus secondary registers keyed directly.

Published list, all 20 stars × (star #, Hc, Zn) = 60 values: 58 are checked and PASS. Two are NOT checked because the ROM disagrees with the manual on both models:
- Star 32 Alioth: Hc printed 66.57 (PDF p.39, clear at 600 dpi); the ROM gives 68.57. Its Zn 334.0 matches.
- Star 29 Gienah: Zn printed 206.2 (PDF p.39); the ROM gives 208.2. Its Hc 30.04 matches.
- Both differ by exactly 2 in a single digit (6 versus 8), with the other coordinate of the same star matching. A wrong opcode or wrong register value would change both Hc and Zn by non-round amounts. This points to transcription misprints in the typeset output: the manual's printouts are HP-97 dot-matrix, where 6 and 8 are easily confused (compare Appendix 3).
- The two values are kept as comments in the scenario. The transcription was not changed.

Totals: 68 expects (10 setup/data-card checks + 58 list values).
- HP-97 68/68 PASS.
- Reload from the ROM-written card: HP-97 68/68, HP-67 68/68 PASS.

Printed outputs, `NAV05.outputs` + `NAV05.setup` (np-pac-outputs, card stamped to scratch only):
- The setup keys all registers (P⇄S for S0-S9), sets no-print mode, keys L/λ and the date.
- `observe E`: HP-97 paper is exactly `22.03***` (GMT at dusk) then `53.***`, after which the program halts. The HP-67 pause sequence is 22.03, 53.
- Then two `observe RS` for 19.24 and 47.5.
- PASS on HP-97 and HP-67. GMT at dusk 22.03 is therefore checked.
- No-print mode is used instead of print mode, because print mode prints the whole list. The plan would then have to include the two values that disagree with the manual.

Not used: Example 2 (PDF p.40) publishes no keystrokes or outputs.

## Investigation of the two mismatches (review hold)
Method:
- I wrote an independent Python model of steps 137-201 (scratch `NAV05/model.py`):
  - dec = 90 - INT(180v)
  - SHA = RND(30·f2 + 347 - 6·n)
  - LHA = SHA + E
  - Hc and Zn by the same spherical formulas.
- E (GHA♈-λ at 22:03 GMT) = 569.3310978 was recalled from the ROM after the run. It is pinned by the published data: with this E, the model reproduces all 58 matching published values exactly. It also reproduces the ROM's two values (68.57 and 208.2).

Which registers encode the two stars:
- Alioth (32): fraction part .19148 of S3 = 85192.19148. Decodes to dec N56, SHA 167. Its partner is star 30 Acrux (integer part), below the horizon.
- Gienah (29): fraction part .59664 of S2 = 41856.59664. Decodes to dec S17, SHA 176. Its partner is star 28 Denebola.
- These decoded values equal the published star table exactly: PDF p.35/36 gives Alioth 167 / N.56 and Gienah 176 / S.17.
- The two stars share no register with each other or with R2/B. No constant is involved beyond the ones every star uses.

Readings in both sources:
- At 600 dpi, the typeset map (PDF p.106) reads S2 41856.59664 and S3 85192.19148, every glyph unambiguous. The dot-matrix dump (PDF p.88) reads the same digits.
- There is no 6/8 conflict between the two sources for S2 or S3. The conflicts are only R2 (60088 vs 6008?) and B (44888 vs 4488?).

Swapping every 6/8 in the relevant registers (model output, star: Hc/Zn):
- S3 swaps:
  - 65192.19148: Alioth unchanged at 68.57/334.0; star 30 rises to 21.25/202.3. That star is not in the published list.
  - 85192.19146: Alioth 69.36/336.6.
- S2 swaps:
  - 41656.59664: star 28 changes to star 39.
  - 41858.59664: Denebola 51.59/242.2.
  - 41856.59864: Gienah becomes star 35.
  - 41856.59684: Gienah 20.28/226.5.
- R2 alternatives (6008x/16941/18941.8...) and B alternatives (44886, 44688, ...) only touch stars 3, 4, 54 and 56, plus a new star 10 or 47. None of them changes Alioth or Gienah. The R2 = ...60086 and B = 44886 readings change only below-horizon stars. They leave all 60 published values unchanged, so they cannot be decided by the example. The typeset reading is kept.
- No single-digit 6/8 change moves exactly 66.57 or 206.2 while leaving the other 58 values unchanged.

Integer search (data only enters as integer dec and SHA):
- No (dec, SHA) pair gives Alioth both Hc 66.57 and Zn 334.0. Zn 334.0 needs (56, 167), which gives 68.57. Hc 66.57 needs (61, 153), which gives Zn 357.1.
- No pair gives Gienah both Hc 30.04 and Zn 206.2. (-17, 176) gives 30.04/208.2. Zn 206.2 with dec -17 needs SHA 174, which gives Hc 30.47.
- So no data value, and no star-table value, can produce the published pair for either star.

Internal consistency of the example:
- The manual publishes no other intermediate values (no LHA, no per-star dec or SHA) apart from the star table and GMT 22.03.
- GMT 22.03 matches the ROM.
- An independent calculation from the star table's dec and SHA, with the E pinned by the 58 matching values, gives Alioth 68.57 and Gienah 208.2.
- The published 66.57 and 206.2 are each a single-digit 8→6 slip in an otherwise consistent star. They are most likely typesetting errors in the example output.

**Conclusion:** there is no supported fix. All data values and the transcription stay as they are. The two values remain unchecked in `NAV05.examples`, with the ROM values recorded as comments.

## Open points
- A full two-sided NAV-05A2 data card cannot be made in a scenario. The harness offers one data-card side (`data write` once), and the ROM asks for side 2 when the secondary registers are non-zero.
  - Needed: a second data side (e.g. `data write2` / `data read2`), or a card built beforehand.
- Report to the manual errata: Example 1, Alioth Hc 66.57 → ROM 68.57; Gienah Zn 206.2 → ROM 208.2.
