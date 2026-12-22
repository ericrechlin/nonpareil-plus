# HP-65 Surveying Pac 1 — inventory and verified programs

**34 numbered programs, 34 listed sides (one card each).** `inventory.json`
records every title, instruction page and listing page; its
`verification_status` is the source of truth for counts.

Primary source: HP's *HP-65 Surveying Pac 1*,
https://literature.hpcalc.org/community/hp65-pac-surveying-de.pdf, 17,695,528
bytes, SHA256 `f6dc2f9ebd44e0e426ec1482e5c5dadc4021b4e0e692bceeaecddb38ce53300a`
(pinned in `tools/fetch_pac_manuals.py`).

**Edition and language.** The remote file name ends `-de` (a German-distribution
scan), but every page, including the instructions and the listings, is in
**English**. The copyright page (PDF p2) reads "© Hewlett-Packard, 1974 —
Printed in U.S.A."; the back cover (PDF p140) carries part number
**00065-90210**. No revision letter or other edition date is printed.
(`pacs/manuals-hp65/README.md` lists 00065-90241 for this pac; the scan shows
00065-90210.)

PDF page = printed page + 2. Listings are printed pp102–135 (PDF pp104–137),
one side per program in program order (printed page = 101 + program number),
**CODE before KEYS**, 35/35/30 rows. Card names follow the manual: headings
"Surveying 1-NNA", card artwork "SURV 1-NNA"; side ids are `Surv1-NNA`. No
archived program bytes are known for this pac; the manual listing is the only
source. Program 5 (Sideshots, p22, listing p106) is present in the scan; the
text layer just misreads its TOC number as "S".

## Method

As for Stat Pac 1/2 and EE Pac 2 (see `../verification-hp65-stat1/README.md`):
hand `CODE | KEYS` transcription of all 100 printed steps, CODE-vs-KEYS
decoding and 35/35/30 shape check (`tools/hp65_listing_check.py`), then
`tools/hp65_manual_pac.py` trial/admit/verify (full ROM key entry, blank-card
capture equal to the transcription, examples on the ROM-written card in a fresh
process and on the packaged card, hashes, wrong-display negative control).

**OCR second reader.** This scan's listing boxes are ruled in black, not
orange, so `hp65_listing_check.py --page` finds no boxes. The second reader
used here is a scratch adaptation of the same routine (black rules; same
tesseract CODE-column read). Its output for every admitted side is in
`logs/programs-*.log`. All disagreements were re-read on the scan: 06A col 3
row 30 (OCR `25 01`, last row clipped by the box rule; scan `35 01`) and 09A
col 2 row 22 (OCR dropped the `34` prefix; scan `34 02`). OCR never edited a
transcription.

**Examples.** This manual prints no keystroke column. Each example is keyed
from its printed data through the program's printed instruction table, using
the p6 quadrant codes (NE 1, SE 2, SW 3, NW 4) and D.MS input form. `DSP . n`
is added only to show printed values at their printed precision (p6 asks for
DSP . 4 for D.MS output). Areas printed with thousands separators are asserted
at DSP . 0.

## Verified programs (1–17)

| Program | Side (printed p) / exported steps | Published example (p) | Exact ROM displays |
| --- | --- | --- | --- |
| 01 Field Angle Traverse | 01A (102) 87 | four-course traverse from N150/E400 (10–11) | 177.966, 224.515, 561.615; 161.491, 356.529, 468.600; 203.690, 232.337, 307.150; 124.000, 149.905, 399.783; area 26591., 0.610 ac |
| 02 Bearing Traverse | 02A (103) 100 | four courses from N200/E800 (13–14) | 120.000, 291.475, 877.668; 88.000, 215.393, 921.890; 101.938, 262.463, 1012.309; 93.000, 352.294, 988.239 |
| 03 Closure for Field Angle and Bearing Traverses | 03A (104) 79 | 01A example closed on 150/400; 02A example closed on 352.100/988.220 (10, 13, 17) | 26591., 0.610, 0.237, S 66.1943 (3), 667.147, 2814.; 0.195, 5.4131 (1), 402.938, 2068. |
| 04 Inverse from Coordinates | 04A (105) 99 | four-point polygon (19–20) | 111.803 N63.2606 (1); 201.556 N7.0730 (1); 199.123 S51.0656 (3); 128.550 S13.2944 (2); 20938., 0.481, 641.033 |
| 05 Sideshots | 05A (106) 89 | two side shots from 224.515/561.615 (23–24) | 88.000, 149.686, 607.925; 120.000, 344.322, 568.412 |
| 06 Coordinate Transformation | 06A (107) 71 | rotate −3° about 150/400 → 100/350 (27) | 165.977, 515.353; 302.698, 429.427; 187.151, 261.767 |
| 07 Compass Rule Adjustment | 07A (108) 72 | 01A traverse + 03A closing coords, then 07A (29–30) | 224.540, 561.673; 356.577, 468.710; 232.414, 307.327; 150.000, 400.000 |
| 08 Transit Rule Adjustment | 08A (109) 95 | p32 register table keyed with STO (31–33) | 224.532, 561.684; 356.576, 468.709; 232.413, 307.327; 150.000, 400.000 |
| 09 Two Instrument Radial Survey | 09A (110) 98 | p35 data (35) | 2000.000, 150.004, check 0.001 |
| 10 Curve Solution—Given Δ & R or Δ & T | 10A (111) 85 | Δ 45.3023 with R; with T (37) | 19780., 2015., 1110.; 223.181, 45.3023, 22.4511, 172.636, 93.602, 177.258 (both) |
| 11 Curve Solution—Given R & T or R & L | 11A (112) 91 | R with T; R with L (39) | same nine values (both) |
| 12 Curve Solution—Given Δ & C or R & C | 12A (113) 92 | C with Δ; C with R (41) | same nine values (both) |
| 13 Elevations Along a Vertical Curve | 13A (114) 74 | G₁ −1.065, G₂ 1.600, L 340, E₀ 614, BC 1700 (43) | 613.327, 613.438, 614.332, 614.910 (with stations); low point 613.276 at 1835.87 |
| 14 Horizontal Curve Layout | 14A (115) 43 | R 900, PC 1257, five stations (44) | 0.3422/18.00, 1.0010/31.50, 1.2207/43.00, 2.0952/67.98, 2.5737/92.96 |
| 15 Triangle Solution—Given SSS or SAS | 15A (116) 94 | p46 triangle, SAS 2489.621/49.2313/3322.312 (46–47) | 2489.621, 48.0000, 2543.150, 49.2313, 3322.312, 82.3647, area 3139466. |
| 16 Triangle Solution—Given SSA | 16A (117) 98 | 2471.360, 1785.871, 39.2131; solutions A and B (48–49) | A: 118.3848, 1054.677, 21.5941, 826481.; B: 61.2112, 2766.994, 79.1717, 2168310. (plus the known values) |
| 17 Triangle Solution—Given ASA or AAS | 17A (118) 83 | 44°, 2700.00, 35° ASA (50–51) | 1910.682, 44.0000, 1577.642, 35.0000, 2700.00, 101.0000, area 1479495. |

**17/34 programs, 17/34 sides verified; 22 published examples, 202 display
assertions per path (404 across written and packaged cards).** Programs 18–34
are inventoried and not yet reached in this pass.

Notes.
- **03, 07** chain cards exactly as the manual describes: 03 runs the 01A and
  02A examples first (p10 and p13 say the closure program then takes the
  correct closing coordinates); 07's p29 register values are "those stored by
  the Field Angle Traverse example", so the scenario runs 01A, then 03A lines
  2–3 (closing N, E into R6/R5), then 07A. The runner substitutes every chained
  card with its ROM-written capture. 02A's run in program 03 is preceded by
  `f REG` then `RTN`, p6's instruction for running one program after another.
- **08** keys the p32 register table (400.000, 150.000, 399.783, 149.905 into
  R5–R8) with the STO procedure printed on p31. Chaining the full-precision
  01A/03A registers instead leaves R8 = 149.904819… and gives 356.577 for
  point 3 N (printed 356.576); every other printed value agrees
  (`logs/Surv1-08A-chain-probe.log`). The printed results are exactly the
  table's rounded inputs.
- **10–12** print one curve without saying which second parameter was given;
  both printed alternatives in each table are run and all nine printed values
  match in every case.
- **15** prints a triangle (3 sides, 3 angles, area) without saying which case
  was given. The scenario uses SAS 2489.621 / 49.2313 / 3322.312, under which
  every printed value matches. The pinned probe
  (`logs/Surv1-15A-case-probe.log`) shows the other readings: SSS reproduces
  every side and angle and gives area 3139466.504 (DSP . 0 shows 3139467.;
  printed 3,139,466); SAS with 48° or 82.3647° computes 2489.622 / 3322.311.
  The program is unchanged; the choice is only which printed triangle data to
  key.
- **16** solution B is the printed alternate ("go to line 5 or 6") with no
  re-entry.
- 04's lat/dep displays (lines 4–5), 08's closing lat/dep after A and 09's
  intermediate displays are not printed and not asserted.

## Reproduce

```sh
python3 tools/hp65_listing_check.py pacs/verification-hp65-surveying/transcriptions/<side>.transcription.txt
python3 tools/hp65_manual_pac.py verify surveying build/hp65-surveying \
  build/stamp-calculators/65/65.kml --manual pacs/manuals-hp65/65-surveying.pdf
```

Logs of each admitted batch are in `logs/` (programs-01-03, -04-06, -07-09,
-10-12, -13-17).

## Programs 18-34 (second reader; admitted on the label-search-fixed core)

16 programs are verified: 19-34, with batch log `logs/programs-19-34.log`, the
reader's `pending/trial-18-34.log` and `pending/listing-checks-18-34.log`. Pac total:
33/34 programs, 33/34 sides, 42 published examples, 570 exact ROM assertions on
written and packaged cards. No outcome differed between the old and fixed cores.

- **18 Bearing-Bearing Intersect is held (not admitted, not excluded).** Printed p119,
  column 3 has only 29 rows: the box's bottom rule follows the 29th row directly, so
  the listing prints 99 steps (`logs/Surv1-18A-col3-29-rows.png`). The tool requires
  100 printed rows. Adding a BLANK row would invent a printed row, unlike EE2-18A,
  whose empty row is visibly printed. The verbatim 35/35/29 transcription and its spec
  are parked as `pending/Surv1-18A.transcription.99-rows.blocked.txt` and
  `pending/18.spec.blocked.json`. A diagnostic probe keying the 99 printed steps
  reproduces both published values, 598.546 and 505.263
  (`logs/Surv1-18A-99-row-probe.log`). Awaiting a root decision.
- 28 and 29 (slope staking): the examples print only inputs, with the catch points'
  H dist labelled "catch pt. location". The scenarios assert the R/S output
  (distance to centreline) against those printed catch-point distances (24.0, 30.0;
  24.0, 32.0) at DSP . 1, by both input methods (C and D). The trial-point "move"
  output has no printed figure and is not asserted
  (`logs/Surv1-28A-29A-move-probe.log`).
- 32: side 2 is printed 214.128; the last digit was read as 8 at 1200 dpi before any run.
- The black-ruled boxes defeat the shared OCR. A scratch black-rule reader, aligned to
  the transcription, was the second reader; its disagreements were all OCR faults,
  re-checked on the scan (for example, 32A's last row, "35 01", is crossed by the rule).

## Program 18 admitted under an accepted unprinted_trailing record

The 99-row listing described above (printed p119, column 3 ends after row 29) is
admitted through a narrow shared-tool record. The verbatim 35/35/29 transcription
is back in `transcriptions/`. The program's `unprinted_trailing` record pins side,
page, column 3, last printed row 29, and the crop `logs/Surv1-18A-col3-29-rows.png`
with its SHA-256, which is re-hashed on every run.

The record applies only after the last printed row of the last column. Step 100
takes exactly the code a cleared HP-65 memory holds. That code is read from the ROM
on every run by `tests/hp65_cleared_memory.c`: fresh ROM, W/PRGM, f PRGM, then SST
through all 100 steps. Every step shows `35 01`, the last framed by the
end-of-memory dashes.

Trial, admit and verify print the use. The published examples are the oracle,
598.546 and 505.263 (`logs/program-18-unprinted-trailing-admit.log`). Pac total:
34/34 programs, 34/34 sides, 43 published examples, 574 exact ROM assertions.
