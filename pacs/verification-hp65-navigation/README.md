# HP-65 Navigation Pac 1 — inventory, verified and excluded programs

**26 numbered programs, 40 listed sides** (13 and 26 have three cards, 14, 15
and 18 two, 17 eight star-data cards), plus inventory entry 27, the Appendix 6
*Star Almanac Cards* (printed pp94–95), which has no printed listing.
`inventory.json` records every title, instruction page and listing page; its
`verification_status` is the source of truth for counts.

Primary source: HP's *HP-65 Navigation Pac 1* (00065-90257),
https://literature.hpcalc.org/community/hp65-pac-navigation-en.pdf, 52,697,228
bytes, SHA256 `443d9403c60f21da10bd507268a61a82835567cba500d8b0723887d616b9ee9c`
(pinned in `tools/fetch_pac_manuals.py`). PDF page = printed page + 2;
listings are printed pp106–145, one side per page, in **KEYS | CODE** order
(OCR runs with `--keys-first`); every page is 35/35/30. The Index of Program
Listings is printed p105. No archived program bytes are known for this pac.

Method: as for Stat Pac 1 and 2 (`tools/hp65_listing_check.py`,
`tools/hp65_manual_pac.py`; see `../verification-hp65-stat1/README.md`).
Printed `↑` is transcribed `ENTER`. Printed negative inputs (e.g. −1.9) are
keyed digits then `CHS`; `f⁻¹ D.MS+` is `f⁻¹` then the `2` key.

## Inventory notes

- Program 12's card is **NAV1-12B** in the manual (instruction pp38–39 and
  listing p117); there is no 12A. The tool derives the evidence/summary record
  id and the scenario file name from the program number, so these read
  `NAV1-12A` / `NAV1-12A.examples`; the side, card file and manifest entry are
  `NAV1-12B`.
- Program 17's eight cards (17A1–17A8) are star data cards for program 18
  (star names per card on p54).
- Entry 27 (Star Almanac Cards, Appendix 6) prints only a skeleton
  (`LBL A/C/E`, values, `STO 3`–`STO 6`, `RTN`, data digits elided) and a
  38-star table; it has no 100-step CODE|KEYS listing and so no listing side. Card
  NAV1-27A holds the skeleton's 21 steps and no data (`skeleton_sides` in
  `inventory.json`); `verify` keys them through the ROM. It is not counted as verified.

## Verified programs (1–13)

| Program | Sides (printed p) / exported steps | Published example (p) | Exact ROM displays |
| --- | --- | --- | --- |
| 01 Length conversions | 01A (106) 84 | 16 m→fth; 27 fth→ft; 2.6 nmi→ft, ÷3 (4) | 0.00, 8.75; 0.00, 162.00; 0.00, 15797.90, 5265.97 |
| 02 Speed, time, and distance | 02A (107) 56 | three examples (6–7) | 23.47; 0.2534, 0.43; 10.50 |
| 03 Time-arc conversion | 03A (108) 95 | 2ʰ25ᵐ36ˢ→min; 258°15′6→H.MS (8) | 0., 145.60; 0., 17.1302 |
| 05 Fuel consumption | 05A (110) 64 | three examples (13) | 7.06; 457.81, 934.84; 0.59, 5.27 |
| 06 Distance to or beyond horizon | 06A (111) 91 | three examples (18) | 3.43; 26.22; 6.28, 5.12, 24.93 |
| 07 Distance by horizon angle / short of horizon | 07A (112) 81 | three examples (20, 22) | 2735.25, 0.45; 2595.50, 0.43; 44.08 |
| 08 Dead reckoning | 08A (113) 100 | single leg; four legs (26) | 30.1447, 139.3808; 33.3751, 120.2834, 33.2521, 120.5432, 0.0000 (note 3), 33.2521, 119.4901, 33.5554, 119.5214 |
| 09 Rhumbline navigation | 09A (114) 100 | two examples (29) | 4135.60, 274.79; 469.31, 10.73 |
| 10 Great circle navigation | 10A (115) 98 | Cape Town area → New York area (33) | 6762.72, 304.48 |
| 11 Great circle computation | 11A (116) 96 | Manila → Los Angeles, via card 10A (36) | 6185.88, 50.32; 16034.0, 4121.1, 3941.6 |
| 12 Composite sailing | 12B (117) 92 | Baltimore → Bordeaux, Lmax 47° (39) | 3016.1, 1856.9 |
| 13 Sextant altitude corrections | 13A1 (118) 96; 13A2 (119) 95; 13A3 (120) 68 | SAC1; SAC1+SAC2; SAC1+SAC3 (41–42) | 1028.1; 1028.1, 1033.6; 3240.9, 3225.1 |

Notes. 01 and 03 also assert the `0.00`/`0.` that the instruction tables print
after each input key. 05 and 09–12 key their printed examples in order on one
card load, as printed. 05 has no `LBL A` and 13A2 none either (printed that
way); A runs from the top of memory. 08's fourth leg (course 090) reproduces
the p25 note 3 behaviour exactly: C stops at 0.0000, R/S continues to the
printed L and λ. 11 runs GC NAV (card 10A, admitted earlier) then GC COMP as
printed. 13 loads cards in the printed order for each example.

## Supplied listing: NAV 1-16B

The manual prints only the A listing of program 16 (printed p125); the physical card
is the B printing (edge code 578). A 99-step listing for it was supplied; it is
recorded in `inventory.json` under `supplied_sides`, transcribed as CODE | KEYS in
`transcriptions/NAV1-16B.transcription.txt`, and checked by `hp65_manual_pac.py verify`:
CODE against KEYS (no mismatch), keyed through the ROM into `NAV1-16B.prog` (98 steps; the
100th memory step is cleared), then run on the program 16 example in `NAV1-16B.examples`.

| Step of the example | Manual (A listing) | A card on the ROM | B card on the ROM | Formula |
| --- | --- | --- | --- | --- |
| Sunrise LMT | 6.3058 | 6.3058 | 6.3114 | 6h31m14.43s |
| Sunrise GMT | not printed | 16.5058 | 16.5114 | 16h51m14.43s |
| Sunset LMT | not printed | 17.2845 | 17.2830 | 17h28m29.57s |
| Sunset GMT | not printed | 27.4845 | 27.4830 | 27h48m29.57s |

The formula column is the standard rising/setting hour-angle equation in double
precision for L 19°30′N, W155°, d −23°24′19.001″, Eq.T 0h00m08s, H −0°50′. The B card
matches it to the displayed digit; the A card is 16 s early on rising. The manual's own
text says only "(6h31m)". The supplied listing differs from the A listing in steps 14-15,
34-35, 45-46 (decimal-to-D.MS conversions), and the shared tail (`LBL 1` before
`CHS f →D.MS RTN`, reached by `GTO 1` from the setting routine). It has no printed page, so
it carries no OCR second reading; the cross-check is the example above.

## Excluded (negative evidence)

| Program | Why | Evidence |
| --- | --- | --- |
| 04 Propeller slip | *(Superseded November 15, 2026: admitted under `settled-manual-formula`, see the section below; the step is row 23, step 58.)* **Printed listing contradicts itself**: p109 column 2 row 21 (step 56, after `. 1 2 x` in the pitch branch) reads KEYS `÷` but CODE `61` (= +). OCR agrees with the printed CODE; a 400 dpi crop confirms both glyphs. Either reading would be a guess and choosing by the published answer (p10: 16.19) is not allowed, so the program is excluded unresolved; no ROM run is claimed. The transcription keeps both columns verbatim and the checker requires exactly this one recorded conflict. | `logs/NAV1-04A-col2-row21-conflict.png`, transcription (hashes and the recorded conflict in `inventory.json`) |

Logs of each admitted batch: `logs/programs-01-06.log`, `-07-10.log`,
`-11-13.log`.


### November 15, 2026: NAV1-04A step 58 settled by the manual's formula (status settled-manual-formula, not verified)

The printed step after `. 1 2 ×` in the pitch branch (program step 58: column 2 row 23 of 35/35/30; the exclusion row above says row 21, step 56, two short) reads KEYS `÷`, CODE `61` (+).
- **The program:** the pitch branch converts the computed pitch in feet back to the
  FF.II form the user keys in. Key B's input conversion (steps 26-35) is
  INT + FRAC ÷ .12; its inverse is INT + FRAC × .12, so the step must be `+`.
  With `÷` the output would be INT ÷ (FRAC × .12).
- **The manual:** Note 2 on p10 says "An output for pitch such as 8.12 (8'12")
  may result: it should be interpreted as 9'0"". Only INT + FRAC × .12 produces that.
- **The ROM** (`logs/NAV1-04A-step56-roundtrip-probe.py`, logs alongside): both
  readings give the published speed 16.19. A round trip worked independently
  (200 RPM, pitch 9.03 = 9.25 ft, 18 % slip, speed 200 × 9.25 × 60 × 0.82 / 6076 = 14.98,
  then that speed solved back for the pitch) returns 9.03 with `+` and 300.00 with `÷`.

The published example never reaches this step, so the two-run rule for "verified"
cannot be met. It was admitted on November 15, 2026 under the distinct status
`settled-manual-formula`: `NAV1-04A.formula.examples` is the constructed round trip,
re-proved on every admit and verify (the step executes in it, `+` passes it, `÷`
fails it with 300.00), and the card's manifest note says so.

## Reproduce

```sh
python3 tools/hp65_listing_check.py pacs/verification-hp65-navigation/transcriptions/<side>.transcription.txt \
  --pdf pacs/manuals-hp65/65-navigation.pdf --page <printed+2> --keys-first
python3 tools/hp65_manual_pac.py verify navigation build/card-pacs-check \
  build/stamp-calculators/65/65.kml --manual pacs/manuals-hp65/65-navigation.pdf
```

## Programs 14-26 (second reader; admitted together because 14-18 share cards)

All 13 programs are verified: 25 sides on printed pp121-145, including the eight star
data cards 17A1-A8 and the three cards each of 26. The batch admission log is
`logs/programs-14-26.log`. Pac total: 25/26 numbered programs, 39/40 sides, 50 published
examples, 452 exact ROM assertions on written and packaged cards. 04 was excluded until November 15, 2026; it is now loaded under the separate status `settled-manual-formula` (below), not counted as verified.
Entry 27 (Star Almanac Cards, Appendix 6) has no printed listing.

- 14 example 3 (p46) prints `30 A 5 D 1980 C E`, but card 14A1 has no LBL D. The p47
  instruction table keys the month with B, which gives the printed 15819.9. Keyed
  literally with D, the ROM shows 16414.7 (`logs/NAV1-14A-example3-keystroke-probe.log`;
  same treatment as EE2-03).
- 17: 94 of the 96 p95 star-table values are asserted, along with the p55 Arcturus
  example. In two places the printed card listing itself disagrees with the table. 17A1
  (p126) keys Aldebaran's SHA as 292.2715 against the table's 292°29′15″. 17A7 (p132)
  keys Rigel's dDEC as `.07` with no CHS against the table's −0′.07. Both were re-read at
  300/400 dpi and transcribed as printed; those two values are not asserted
  (`logs/NAV1-17A-star-table-probe.log`).
- Display-format-only keys: 14 keys `DSP . 1` first, and 18 example 2 keys `DSP . 2`.
- 25A, 26A1 and 26A3 have no LBL A, so A starts at the top of memory, as printed.
