# HP-65 Chemical Engineering Pac 1 — inventory and verified programs

**18 numbered programs, 40 listed sides** (02, 13, 14 and 17 have three cards;
04, 07, 08, 16 and 18 two; 06 five; 10 six). `inventory.json` records every
title, instruction page, listing page and side title. Its `verification_status`
is the source of truth for counts.

Primary source: HP's *HP-65 Chemical Engineering Pac 1 (Thermal and Transport
Science)*, https://literature.hpcalc.org/community/hp65-pac-chemical-en.pdf,
49,315,275 bytes, SHA256
`acfcde1ff57b7a8ef86dd45ae6345b3dbc1434661b0f2bcc5ff20883e0533d67` (pinned in
`tools/fetch_pac_manuals.py`). PDF page = printed page + 2. The table of
contents (p1) lists programs 1–18, with instruction pages 8–88. The "Program
Listings" divider is p95, and the listings are printed pp96–135. Each card side
has its own page, headed `Chm E1-NNA[k]` (side IDs `ChmE1-NNA[k]`). Every page
prints **KEYS | CODE** in orange boxes with 35/35/30 rows. Transcriptions are
stored as `CODE | KEYS`, and the shared OCR runs with `--keys-first`. No
archived program bytes are known for this pac.

Method: as for Stat Pac 1/2 (`tools/hp65_listing_check.py`,
`tools/hp65_manual_pac.py`; see `../verification-hp65-stat1/README.md`).
Printed KEYS `↑` is transcribed `ENTER`. The shared `--page` OCR finds the
orange boxes on every page. Where it disagreed with a transcription, the scan
was re-read; see `review/README.md`. Scenarios carry the printed keystrokes as
comments above each keycode line.

## Verified programs (1–9)

| Program | Sides (printed p) / exported steps | Published example (p) | Exact ROM displays |
| --- | --- | --- | --- |
| 01 Ideal gas equation of state | 01A (96) 80 | 0.63 mol, 25000 cm³, 1200 K; 513 °R, M 29 (9) | inputs 0.00; P 2.51, 2.48; v 12.92, ρ 0.077, 0.094 |
| 02 Redlich-Kwong equation of state | 02A1 (97) 62; 02A2 (98) 94; 02A3 (99) 100 | v 800, T 400 on card 1; CO₂ at 50 atm, 500 K on card 3, then card 2 at v 600 (13) | P 36.27; v 782.64; T 405.77 |
| 03 Reversible polytropic process | 03A (100) 91 | n 1.43, V₁/V₂ 8.5, 300 K, 1 atm (15) | 2.51, 752.96, 21.33, 21.33 |
| 04 Isentropic flow | 04A1 (101) 96; 04A2 (102) 99 | k 1.38, M .93; k 1.74, A/A* 1.60 supersonic (19) | 0.86, 247.35, −25.65, 0.58, 16.11; 0.00, 0.38, 0.10, 0.27, 2.11 |
| 05 Normal shocks | 05A (103) 100 | k 1.47, M_y .73; k 1.43, M_x 2.3 (22–23) | 1.43, 1.32, 1.71, 2.25, 0.95; 0.54, 42.34 |
| 06 Fluid transport numbers | 06A1 (104) 80; 06A2 (105) 56; 06A3 (106) 80; 06A4 (107) 56 (06A5 p108 cross-checked, not shipped) | water at 60 °F; Nu 6.47 (30) | Re 1.517×10⁶, 1.516×10⁶; Pr 8.047; h 1.222×10⁻³ (06A3: see program 9) |
| 07 Fanning friction factor, conduit flow | 07A1 (109) 100; 07A2 (110) 97 | heat-exchanger tubes; gate-valve system, iterated (36–37) | 83333.33, 0.010, 0.000, 0.000, 163.809, 84.530, 0.587; 250000.00, 0.004, 17.012, 0.003, 17.729, 0.003, 17.784, 0.873 |
| 08 Conservation of energy | 08A1 (111) 97; 08A2 (112) 73 | water tower (English); converging passage, reservoir (SI) (40–41) | 43.33, 42.66, 80.21, 0.14, 1424.29; −52710.82; 245.17, 208.39, 20000.00, 4167826.25 |
| 09 von Kármán analogy | 09A (113) 97 | Sc 3.7, f .011; air in a duct via 07A2 → 09A → 06A3 (43–44) | 0.0023, 0.0338; 0.0168, 0.0114, 0.0006, 2.1068 |

Batch logs: `logs/programs-01-03.log`, `logs/programs-04-05.log`,
`logs/program-08.log` and `logs/programs-06-07-09.log`. Programs 6, 7, 8 and 9
passed one joint trial. Program 8 was admitted first (it needs no other card),
and 6, 7 and 9 followed in one batch because their scenarios chain each other's
cards. `verify` passes: 9/18 programs, 17/40 sides, 18 published examples and
138 exact ROM assertions (written/reloaded + packaged), with the negative
control rejected.

Notes.
- **Displays.** Scientific displays are asserted as the ROM shows them in
  compact form: `1.51706` = 1.517×10⁶ (DSP 3) and `1.222-03`. Program 8's
  printed "20000 (kg/s)" is the FIX 2 display 20000.00. Input steps that the
  step tables print as "0.00" (programs 1 and 4) are asserted only where the
  example keys them separately.
- **No LBL A.** Cards 02A3, 04A1, 04A2, 05A, 07A1, 08A1 and 09A have no
  `LBL A`, as printed. A runs from the top of memory.
- **Duplicate labels.** 04A1 has three `LBL 1` and 05A two `LBL D` and two
  `LBL E`. Successive D and E presses on 05A reach the routines in the printed
  order (Ty/Tx then ρy/ρx; Py/Px then Poy/Pox), as the p22 table requires.
- **Register 9.** On 07A1, `STO 9` and `RCL 9` print as two rows each, and the
  ROM keeps them as two steps. 02A2, 02A3, 07A1, 07A2 and 08A1/2 print
  `STO −`/`STO +`/`STO ×` and the register as separate rows; the ROM capture
  matches.
- **Chained cards.** Examples chain cards exactly as printed. Program 2: card 3,
  then card 2 with the other variables unchanged. Program 7: 06A1 → 07A1 → 07A2,
  iterating 07A1/07A2. Program 9: 07A2 → 09A → 06A3. Program 6 example 2 reuses
  R8 (x) and R6 (k), as p30 says.
- **Display format.** Program 7 example 2 begins with `DSP . 2` (display format
  only). Its first printed display, 250000.00, is in the default FIX 2 format,
  and example 1 had left DSP . 3. Without it the ROM shows 250000.000.
- **Program 4 example 2** waits for the A/A* iteration to finish before
  asserting 0.00.

## Program 6: partial KEYS glyph on 06A3 (accepted keys_partial record)

p106 (ChmE1-06A3), column 2 row 2 (step 37) prints CODE `35 21`. Its KEYS cell
shows only `g ≠ y`: the `x` glyph is absent at 600 dpi
(`review/ChmE1-06A3-col2-rows1-4.png`, SHA256 `52e19347…`). The same
`0, g x≠y, 0, RTN` input pattern is printed fully 15 times across 06A1–06A5,
and OCR reads the CODE as `35 21`.

- **Transcription.** It keeps `35 21 | g ≠ y` verbatim. The checker reports
  exactly that one mismatch.
- **Why this record applies.** The visible glyphs `g ≠ y` fit exactly one HP-65
  instruction, `g x≠y`, which equals the CODE decoding. That makes it a
  partially inked cell, not a CODE/KEYS conflict.
- **Decision.** It is accepted through the program's `keys_partial`
  record (side, page, step, code, visible glyphs, the single consistent
  instruction, and the crop with its hash). `hp65_manual_pac.py` re-derives the
  "exactly one consistent instruction" rule and re-hashes the crop on every
  run. Admit and verify print
  `KEYS-PARTIAL accepted: ChmE1-06A3 p106 step 37 CODE 35 21 visible 'g ≠ y' -> g X!=Y only`.
- **Step executes in a published example.** Step 37 is in 06A3's `LBL C` input
  routine. Program 9's p44 example presses C on 06A3. The step trace
  `logs/ChmE1-06A3-step37-trace.log` (tests/hp65_step_trace.c, packaged cards,
  key line split only for attribution) shows steps 35–40 (C: STO 7, 0, g x≠y,
  0, RTN) executing during that C press. The p44 values 0.0006 and 2.1068
  follow.
- **Evidence before the decision.** Both runs were made before the record
  existed and are kept: `logs/ChmE1-06A3-keys-glyph-probe.log` and
  `logs/programs-06-07-diagnostic-probe.log`. They are diagnostic trials with a
  scratch copy whose only change is that KEYS cell. All program 6 and program 7
  values pass in them.

**Published example coverage.**
- **Shipped.** Program 6 ships 06A1, 06A2 and 06A4, which the p30 examples
  load. It also ships 06A3, whose oracle is program 9's p44 example. 06A3 is
  recorded under program 6 and exercised by the program 9 scenario.
- **Independent checks.** No published example loads 06A5 (Schmidt number,
  p108). The card is in the library with its photographed label and code 425.
  The [ROM scenario](ChmE1-06A5.checks) exercises the four calculations using
  values worked out from the formula on p25, following the procedure on p29.

Programs 10–18: see inventory status (assigned to a second reader).

## Reproduce

```sh
python3 tools/hp65_listing_check.py pacs/verification-hp65-chemical/transcriptions/<side>.transcription.txt \
  --pdf pacs/manuals-hp65/65-chemical.pdf --page <printed+2> --keys-first
python3 tools/hp65_manual_pac.py verify chemical build/hp65-chem build/stamp-calculators/65/65.kml \
  --manual pacs/manuals-hp65/65-chemical.pdf
python3 tools/test_hp65_listing_check.py
```

## Programs 10-18 (second reader)

All 9 programs are verified: 22 sides, printed pp114-135. The batch log is
`logs/programs-10-18.log`, and the reader's combined trial is
`logs/programs-10-18-trial.log`. Published-example coverage: 18/18 programs,
39/40 sides, 37 published examples and 300 exact ROM assertions on written and
packaged cards. The independently checked 06A5 brings the library to 40 sides.

- 13: the printed Gr values (1.003104×10⁹, 7.021728×10⁸, 6.018624×10⁸) are asserted
  as the ROM's scientific display, mantissa with trailing zeros plus exponent, e.g.
  `1.00310400009`.
- 15: the printed "≈4 hr. 10 min." after RCL 7 f →D.MS is asserted as the display 4.10.
- 17 keys `DSP . 2` before example 2 (display format only; example 1 leaves four decimals).
- 10: the flashing zeros after RCL 5 C on 10A4/10A5 are not asserted; the printed CLX
  stops each flash. Iterative keys (10A6 C, 14A3 C/D, 15A D) wait to finish.
- Duplicate labels (10A2 E; 16A1 D; 16A2 A/B/C; 17A1-A3 D three times) and missing LBL A
  (10A6, 14A1, 14A3, 17A1-A3) are as printed and pass on the label-search-fixed core.
- Example 12-1 keys `300 ENTER 110 -`, while its text says 100°F; the printed 9500.00
  result corresponds to the keyed 110.
