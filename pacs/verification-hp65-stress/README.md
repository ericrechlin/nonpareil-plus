# HP-65 Stress Analysis Pac 1 — inventory and verified programs

**25 numbered programs, 39 listed sides** (07 and 12 have two cards; 17, 18,
19 and 20 three; 21 five). `inventory.json` records every title, instruction
page, listing page and printed listing heading; its `verification_status` is
the source of truth for counts.

Primary source: HP's *HP-65 Stress Analysis Pac 1* (March 1975),
https://literature.hpcalc.org/community/hp65-pac-stress-en.pdf, 52,019,080
bytes, SHA256 `1300f309d001a7c06192d2bcf8d5c31380610fcc24598bcef75ce7462c967e4d`
(pinned in `tools/fetch_pac_manuals.py`). 172 PDF pages; **PDF page = printed
page + 2**. Instructions/examples printed pp8–123, register allocations
pp124–125, listings printed pp128–166 (one side per page, header p127), printed
in **KEYS | CODE** order (OCR runs with `--keys-first`), columns 35/35/30 on
every page. Card names are the manual's own (`SA1-NNA`, `SA1-NNAk`). No
archived program bytes are known for this pac.

Method: as for Stat Pac 1/2 and EE Pac 2 (`tools/hp65_listing_check.py`,
`tools/hp65_manual_pac.py`; see `../verification-hp65-stat1/README.md`).
Many listings begin without `LBL A` (A runs from the top of memory, as
printed); `STO 9`/`RCL 9` and storage arithmetic print as separate rows and are
separate ROM steps.

## Verified programs (1–25)

| Program | Sides (printed p) / exported steps | Published example (p) | Exact ROM displays |
| --- | --- | --- | --- |
| 01 Two-dimensional vector operations | 01A (128) 67 | three loads, resolve on 175°; A+B=C; crank (9–10) | 0.00, 0.00, 270.12, 178.94, 111.15, 78.86; 116.57, −127.66; 3803.56, −271.89 |
| 02 Static equilibrium of a point | 02A (129) 84 | three structures (14–15) | −664.38, 437.50; 2923.80, −2747.48; 5150.79, 2945.08 |
| 03 Static equilibrium of a rigid body | 03A (130) 86 | points A and B; lever (18–19) | 148.66, −72.27, −1047.08; 148.66, −72.27, 368.95; 194.91, −132.63, −51.53 |
| 04 Rectangular sections | 04A (131) 77 | b=3, h=5; I=40 (21) | 0.00, 0.00, 31.25, 42.50, 15.00, 3.84 |
| 05 Circular sections | 05A (132) 99 | I=60; d=10 (23) | 0.00, 2.96, 120.00, 27.46; 0.00, 490.87, 981.75, 78.54 |
| 06 Annular sections | 06A (133) 93 | dᵢ=3, I=10; dₒ=4.5 (25) | 0.00, 0.00, 4.11, 20.00, 6.18; 0.00, 16.15 |
| 07 Composite section properties | 07A1 (134) 99; 07A2 (135) 98 | rectangle; channel; four-part section (31–35) | 15.00, 15.00, 2.50, 1.50, 45.00, 125.00, 11.25, 31.25, 0.00, 11.25, 31.25; 49.00, 6.54, 5.19, 2256.33, 3676.33, 1890.25, 5932.67, 934.49, 1580.00, 225.61, −17.48, 863.46, 1651.04, 2514.49; 34.24, 2.93, 3.93, 1215.95, 747.01, 0.00, 1962.96, 686.79, 452.82, −394.56, −36.74, 981.34, (158.27, see below), 1139.61 |
| 08 Bending / torsional shear stress | 08A (136) 54 | beam moment; shaft torque (J on card 05A); stress (37–38) | 0.00 ×3, 24000.00; 1.57, 18849.56, 1570.80; 7894.74 |
| 09 Linear or angular deformation of a shaft | 09A (137) 78 | drive bar (J on card 05A, DSP .4); coupler (42) | 0.0019, 0.3789, 21.7105; 0.01 |
| 10 Thin-walled pressure vessels | 10A (138) 68 | basketball; steam pipe (46) | 669.60; 0.13 |
| 11 Thick-walled cylinders | 11A (139) 68 | rᵢ=1, rₒ=2, r=1, 1.25, 1.75, 2 (49) | −10000.00, 16266.67, −5272.00, 11538.67, −1155.10, 7421.77, −150.00, 6416.67 |
| 12 Interference fits | 12A1 (140) 76; 12A2 (141) 92 | choke (DSP .5/.2); concentric cylinders (54–55) | 0.00158, 22727.27, 27727.27, −22777.78, −27777.78; 3802.98, 11023.13, 14826.11, −8081.33, −11884.31, 11023.13, 15967.00, −7016.50, −11884.31 |
| 13 Mohr circle for stress | 13A (142) 75 | sx=25000, sy=−5000, sxy=4000 (58) | 25524.17, −5524.17, 7.47, 15524.17, −37.53 |
| 14 Soderberg's equation for fatigue | 14A (143) 95 | Pmin=2000, A=0.5, unknown Pmax (62) | 8888.89 |
| 15 Circular plates, simply supported edges | 15A (144) 100 | manhole cover, P=1500; ¼ in plate, W=50 (66) | 0.01, 8119.49; 0.0464, 24750.00 |
| 16 Circular plates, fixed edges | 16A (145) 93 | cap at 50 and 60 psi; mirror, P=6 (70) | 0.02, 21600.00, 0.03, 25920.00; 0.00626 |
| 17 Rectangular plates | 17A1 (146) 81; 17A2 (147) 98; 17A3 (148) 72 | simply supported, concentrated (17A1→17A2); welded, distributed (17A1→17A3) (76) | 0.00, 0.0311, 5027.16; 0.00, 0.0036 |
| 18 Cantilever beams | 18A1 (149) 59; 18A2 (150) 100; 18A3 (151) 99 | linear load at x=5,10,15,20 (18A3); two point loads (18A1); point + own weight (18A1→18A2) (84–85) | 16 values −0.00162 … 0.00000; −0.00012, −0.00009, −0.00112, −0.00134; 0.04364, −0.05823, −0.01459 |
| 19 Simply supported beams | 19A1 (152) 96; 19A2 (153) 99; 19A3 (154) 89 | applied moment at x=0,24,48,60 (19A3); slope at x=38 (19A1→19A2); total moment (19A1→19A2→19A3) (91–92) | 16 values 0.00000 … 138.88889; 0.00096, 0.00237, 0.00333; 4000.00, 10000.00, 22662.50, −5000.00, 31662.50 |
| 20 Beams fixed at both ends | 20A1 (155) 93; 20A2 (156) 95; 20A3 (157) 91 | applied moment at x=114 (20A3); moment at x=0 and deflection at x=40 (20A1/20A2) (99–100) | 0.08, 0.01, 15171.43, −1060.71; −5555.56, −46875.00, −52430.56, −0.08, −0.02, −0.10 |
| 21 Beams fixed at one end, simply supported at the other | 21A1 (158) 99; 21A2 (159) 96; 21A3 (160) 96; 21A4 (161) 99; 21A5 (162) 99 | point load at x=0,24,48 (21A1), 72 (21A2); wall moment/shear (21A1→21A3→21A4) (109–110) | 16 values 0.00 … 3111.11; 25.00, −7355.35, 480.55, −5120.00, 400.00, −342.04, −12817.39, −88.41, 792.15 |
| 22 Compressive buckling | 22A (163) 96 | piston rod I; bridge column P (113) | 0.00 ×3, 3.242×10⁻³; 0.000×10⁰, 2.249×10⁵ |
| 23 Eccentrically loaded columns | 23A (164) 85 | 50 ft column, 8000 lb at 6 in (115) | 0.74, 53936.76, 2151.02 |
| 24 Rectangular reinforced concrete sections | 24A (165) 80 | M=200000, b=8 (118) | 0.0170, 0.4545, 13.1478, 1.7881, 5.9757 |
| 25 Bolt torque | 25A (166) 99 | head bolts, W=11000; T=1680 (122) | 0.00 ×3, 1876.03, 156.34, 114335.98, 9850.61 |

Notes on the published examples (programs unchanged in every case):

- **03 example 2 (p19)** breaks the keystroke line as `… E B 20` / `20 ↑ 40 ↑
  150 E B …` with no ↑ between the two 20s. The figure gives the second force
  at 20 in on a 20° line (θr=20, r=20), keyed per the p17 table order
  θr ↑ r ↑ θF ↑ F E B. Literal `2020` gives the same resultant (194.91,
  −132.63) but a moment of −244453.79; the figure data gives the printed −51.53
  (`logs/SA1-03A-example2-keystroke-probe.log`).
- **07 example 3 (p35)** prints I_x̄φ = 158.57; the ROM shows **158.27**, which
  is what the manual's own printed values imply: J_φ 1139.61 (printed next, and
  matched) = I_ȳφ 981.34 + I_x̄φ, and the principal moments of the printed
  686.79/452.82/−394.56 are 981.34 and 158.27. That one display is keyed and
  not asserted; all other 38 displays of the three examples are asserted
  (`logs/SA1-07A-example3-p35-misprint-probe.log`, crop
  `logs/SA1-07A-p35-158.57.png`). **This treatment is to be confirmed.**
- **12 example 2 (p55)** heads the stress keystrokes "using card SA 1-12A1" a
  second time; on 12A1 A is the diameter-input routine (ROM shows 0.00). The
  p53 table (step 10 "Enter SA1-12A2") and example 1 use 12A2, which gives every
  printed stress (`logs/SA1-12A-example2-card-probe.log`).
- 08 example 2 and 09 example 1 compute J on card 05A first, as printed; the
  runner substitutes the ROM-written 05A. 09 example 2 is printed in FIX 2
  after example 1's `DSP . 4`; the scenario keys `DSP . 2` (display format
  only). Printed comma separators (11: "−10,000", "16,266.67") are shown by the
  ROM without them. Display outputs of 0.00 after inputs are the instruction
  tables' printed outputs.

Notes on the published examples for 13–25 (programs unchanged in every case):

- **19 example 1 (p91)** prints `92 ↑ 30 EEX 6 ↑ 72 A`; the p90 figure gives
  I = 0.92 in⁴ and the scenario keys `.92`. Literal 92 leaves every moment and
  shear right but every deflection and slope 100× too small; .92 gives all 16
  printed values (`logs/SA1-19A-example1-I-probe.log`). 19 example 3 prints the
  final sum as "31662.5"; FIX 2 shows 31662.50.
- **19 and the HP-65 label-search fix.** 19A1's slope routine (`LBL D D g LST X
  …`, steps 60–62) calls D as a subroutine and needs the deflection routine's
  LBL D at step 17 (its last x, P·b/(6EIℓ), is the factor `g LST X` recovers).
  On the old core's forward search the call reached the moment LBL D at step 80
  and example 2 showed 70984.00000 instead of 0.00096
  (`logs/SA1-19A-example2-old-core-probe.log`, superseded). On the fixed core
  (in-program calls search from the top of memory, Owner's Handbook) every
  printed value of all three examples matches; the step trace shows the call
  reaching step 17 (`logs/SA1-19A-example2-new-core-probe.log`).
  `tools/hp65_label_search_scan.py` flags no other side of this pac. Programs
  13–18 were first admitted on the old core and re-run as a trial on the fixed
  core with identical results (`logs/programs-13-18.log`).
- Display-format-only keys: 15 example 2 prints the stress in FIX 2 after
  `DSP . 4` (scenario keys `DSP . 2`); 19 example 3 is printed in FIX 2 after
  example 2's FIX 5 (`DSP . 2`). 22's `DSP 3` is scientific notation, asserted
  compact (`3.242-03`, `2.24905`). 21 example 2 prints "25 in" after C (a, shown
  as 25.00). 24's last two lines and 25's `12 ÷` are printed keyboard arithmetic
  on the program's results, keyed as printed. 0.00 after inputs in 22 and 25 are
  the instruction tables' printed outputs.
- **21A5** (x ≥ a, applied moment) has no published example and is not
  exercised by any asserted display. A non-asserted consistency probe
  (`logs/SA1-21A5-continuity-probe.log`) shows 21A4 and 21A5 giving identical
  deflection and slope at x = a. **21A5 is admitted on listing
  cross-checks only; please confirm.**
- Listing reading: p155 (20A1) col 3 and p159 (21A2) col 2 were hand-counted at
  250 dpi: 30 and 35 rows as printed (tesseract reads 31 and 36). Many sides of
  17–21 and 22, 23, 25 have no `LBL A` (A runs from the top of memory); 24 has
  two `LBL B` (successive B presses alternate, as its table directs); 22's
  `STO ÷ 1` / `STO x 1` and 17's `STO 9`/`RCL 9` print as separate rows.

**Status: Stress Analysis Pac 1 is complete: 25/25 programs, 39/39 sides
verified, 48 published examples, 243 display assertions per path (486 across
written and packaged cards).**

## Reproduce

```sh
python3 tools/hp65_listing_check.py pacs/verification-hp65-stress/transcriptions/<side>.transcription.txt \
  --pdf pacs/manuals-hp65/65-stress.pdf --page <printed+2> --keys-first
python3 tools/hp65_manual_pac.py verify stress build/card-pacs-check \
  build/stamp-calculators/65/65.kml --manual pacs/manuals-hp65/65-stress.pdf
```

Logs of each admitted batch are in `logs/` (programs-01-07, -08-12, -13-18, -19-25).
