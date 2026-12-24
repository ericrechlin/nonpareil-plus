# HP-65 Machine Design Pac 1 — inventory, verified and excluded programs

**35 numbered programs, 40 listed sides** (04, 10 and 20 have two cards, 09
three). `inventory.json` records every title and page; its
`verification_status` is the source of truth for counts. This check covered
programs 1–17 (admitted or excluded); programs 18–35 are inventoried and
`not-execution-verified` (assigned to a separate trial-only reader).

Primary source: HP's *HP-65 Machine Design Pac 1*,
https://literature.hpcalc.org/community/hp65-pac-machine-en.pdf, 70,827,047
bytes, SHA256 `250983d13cfa8a27e843740d81eacc945f6ffebc5887b7e880a9c40d9f45d67f`
(pinned in `tools/fetch_pac_manuals.py`). 228 PDF pages; PDF page = printed
page + 2. Program descriptions pp8–177 (contents pp2–3), register allocation
p178, listing index p181, listings printed pp182–221, one page per card side
headed with the card name (`MD1-01A` … `MD1-35A`), printed **KEYS | CODE**
(transcriptions are stored `CODE | KEYS`; OCR runs with `--keys-first`), every
page 35/35/30 rows in orange boxes. Printed `↑` is transcribed `ENTER`. No
archived program bytes are known for this pac.

## Method

As for Stat Pac 1/2 and EE Pac 2 (see `../verification-hp65-stat1/README.md`):
hand CODE|KEYS transcription from the scan, CODE-vs-KEYS decoding and shape
check, OCR second reader, `tools/hp65_manual_pac.py` trial/admit/verify (all
100 steps keyed through the ROM, blank-card capture equal to the
transcription, examples on the ROM-written card in a fresh process and on the
packaged card, hashes, wrong-display control). On printed pp195 (10A2) and 199 (14A) the shared
`--page` reader finds only 8 orange rules (a faint middle rule);
`review/ocr_orange.py` is the same reader with a lower rule threshold
(navigation only). OCR disagreements are listed in `review/README.md`.

Where the printed keystrokes elide rows ("⋮", "and so on") but the page prints
a full solution table, the scenario keys the printed sequence for every table
row and asserts every table value (programs 04, 06, 10, 11, 12, 14, 15).
Where the procedure keys a user function into program memory in W/PRGM
(06, 09, 16, 17), the scenario does exactly that (`mode program` / `mode run`)
and asserts the printed W/PRGM display (15, 12, 14). Long-running loops
(07, 09) wait for the program to stop before the next key.

## Verified programs

| Program | Sides (printed p) / exported steps | Published example (p) | Exact ROM displays |
| --- | --- | --- | --- |
| 01 Constant acceleration—time | 01A (182) 71 | automobile; flywheel (9–10) | 7.33, 348.33, 84.33; 2395.83, 2437.22, 2595.83 |
| 02 Constant acceleration—velocity | 02A (183) 85 | engine 1000→5000 RPM (13) | 150000.00, 80.00, 2.00, 0.40 |
| 05 Vibration forced by F₀ cos ωt | 05A (187) 99 | 400 lb weight at resonance (28–29) | 13.90, 0.72, 8.63, 1.57, 0.71, −1.46, −137.50 |
| 06 Forced oscillator, arbitrary function | 06A (188) 76 | f(t) polynomial keyed under LBL E; f(t) from a graph via R/S RTN (32–37) | every printed keystroke value and all 5 + 14 solution-table rows (x, ẋ, ẍ) |
| 07 Fourier series | 07A (189) 98 | N = 12 pressure data, cosine coefficients (41–42) | 1.300 01; a₀…a₅ 2.000 01, 1.500 01, 3.300 −08, −5.000 00, 2.200 −08, 2.996 00 |
| 08 Critical shaft speed | 08A (190) 91 | 2 in steel shaft, two masses (47) | 5.65 09, 2.98 −03, 5.04 −03, 1.53 −03, 2.24 −03, 4.98 −03, 1.12 −03, 44.15, 2648.85 |
| 09 Four bar function generator | 09A1 (191) 78; 09A2 (192) 99; 09A3 (193) 84 | f(x) = √x keyed under LBL B; link ratios alone (52–54) | 0.77, −0.30, −10.88, 3.04, −12.56; 1.5020, 0.6658, 0.7294, 0.1557 |
| 10 Progression of four bar system | 10A1 (194) 100; 10A2 (195) 78 | shaker linkage, θ = 0…−330 (60–62) | 6.00 and all 12 solution-table rows (φ, φ̇, φ̈, α, α̇, α̈) |
| 11 Linear progression of slider crank | 11A (196) 99 | in-line and 1.5 in offset (66–68) | 502.65, both 7-row tables, 9.00/5.00/4.00, 8.87/4.77/4.10 |
| 12 Angular progression of slider crank | 12A (197) 91 | in-line and 1.5 in offset (72–75) | 502.65, both 7-row tables, 16.60/−16.60/33.20, 30.00/−4.10/34.10 |
| 13 Cam data storage | 13A (198) 40 | no example of its own (p76); program 14's example keys it (81–83) | 1.00, NEXT 7.5000, 40.0000, 4.5000 and every 14A value |
| 14 Harmonic cam—radial roller follower | 14A (199) 99; data card 13A | fall 130°, rise 40° (81–83) | all 19 solution-table rows (θ, y, dy/dθ, d²y/dθ², α, r_g, η) |
| 15 Harmonic cam—flat faced follower | 15A (200) 96; data card 13A | rise 1.0 in over 110° (87–89) | all 12 solution-table rows |
| 16 Roller follower cam function generator | 16A (201) 61; data card 13A | y = (θ/β)^½ keyed under LBL D/E (93–95) | 0.20, 0.00 and all 9 rows (θ, y, r_g, η) |
| 17 Flat faced follower cam function generator | 17A (202) 67; data card 13A | same function (99–101) | 0.00 and all 9 rows |

Program 13's scenario is program 14's published example (13A is only a data
card; p76 describes it as the cam-data store for programs 14–18). 13A has
three `LBL D` routines (Rb, Rg, Rr); the printed `12 D 0 D 1 D` stores them in
order, and NEXT (E) links the two cam portions as p83 prints. 01, 03, 06, 13
and the cam cards have no `LBL A`; A runs from the top of memory as printed.
08's printed displays are scientific (`DSP 2`, e.g. `5.6509` = 5.65×10⁹). 07
asserts the printed rounding residues 3.300 −08 and 2.200 −08 exactly as the
ROM shows them. 09A3's printed .6658 etc. are shown by the ROM as 0.6658.

**Programs 1–17: 15 counted in the published-example verification inventory (18 sides), plus programs 03 and 04 in the Card Library.**

## Catalog readings for the two listing discrepancies

| Program | Reading and replay | Evidence |
| --- | --- | --- |
| 03 Kinetic Energy, step 76 (p184) | The manual misprints CODE 34 01 in the g NOP padding. KEYS gives g NOP, whose code is 35 01. The padding starts after the final R/S at step 62. The exported file omits that trailing padding, and the HP-65 reproduced all three published displays. | `logs/MD1-03A-conflict-probe.log`, `logs/MD1-03A-col3-row6-conflict.png`, `MD1-03A.examples` |
| 04A1 Free Vibrations, step 34 (p185) | The bundled instruction is CODE 35 08 (g R↓). The Y, Z and T registers all hold the critical-damping value at that step, so either rotation supplies the same value for the comparison. The alternate can leave different data in T after the routine. Both readings reproduce all 106 published displays with 04A2. | `logs/MD1-04A1-col1-row34-conflict.png`, `logs/MD1-04A1-step34-*.log`, `MD1-04A.examples` |

The two programs are in the Card Library. The original scan and historical
alternate-reading probes are preserved in the verification inventory.

## Supplied listing: MD1-10B1

The manual prints only the A1 listing of program 10 (printed p194); the physical card
is the B printing (edge code 623). A 100-row listing for it was supplied; it is recorded
in `inventory.json` under `supplied_sides`, transcribed as CODE | KEYS in
`transcriptions/MD1-10B1.transcription.txt`, and checked by `hp65_manual_pac.py verify`:
CODE against KEYS (no mismatch), keyed through the ROM into `MD1-10B1.prog` (92 steps; the
eight NOP steps 93-100 are cleared), then run on the manual's worked example (printed
pp60-62) in `MD1-10B1.examples`: all 49 card-1 answers, for theta = 0 to -330 degrees, the
same as the A1 card gives.

The supplied listing differs from the A1 listing from step 36 on: steps 36, 39 and 42 use
registers 5, 5 and 4 where the A1 listing uses 4, 4 and 5, and steps 47-92 compute the
same results in a different order (it ends after 92 steps, where A1 uses all 100). It has
no printed page, so it carries no OCR second reader; the cross-check is the worked
example, whose 49 answers exercise labels A, B, C, D and E.

## Reproduce

```sh
python3 tools/hp65_listing_check.py pacs/verification-hp65-machine/transcriptions/<side>.transcription.txt \
  --pdf pacs/manuals-hp65/65-machinedesign.pdf --page <printed+2> --keys-first
python3 -I pacs/verification-hp65-machine/review/ocr_orange.py pacs/manuals-hp65/65-machinedesign.pdf <pdf page> <transcription>
python3 tools/hp65_manual_pac.py verify machine build/hp65-mach build/stamp-calculators/65/65.kml \
  --manual pacs/manuals-hp65/65-machinedesign.pdf
```

Logs of each admitted batch are in `logs/` (programs-01-08, -09-12, -13-17).

## Programs 18-35 (second reader)

All 18 programs are verified: 19 sides, printed pp201-221. The batch log is
`logs/programs-18-35.log`, and the reader's combined trial (13, 14 and 18-35) is in
`logs/programs-18-35-reader-trial.log`. Pac total: 33/35 programs, 37/40 sides, 54
published examples, 2074 exact ROM assertions on written and packaged cards.
03 and 04 remain outside those verification counts and are available in the
Card Library as described above.

- 18 runs cards 13A -> 18A -> 13A -> 18A as the manual directs, keying f and f′ in
  W/PRGM after GTO D. It checks all 11 rows of the p105 table and the p106 continuation.
- 24's second example prints only its final value.
- 29: p150 prints `.018464`; the HP-65 display shows `0.018464`.
- 32's p162 E key is smudged and was confirmed as E. 34 checks all 16 bolt points of
  the p170 table.
- 27A uses GTO 7 and GTO 5 with no matching labels, and 28A has no LBL B (B starts at
  the top of memory). Both are transcribed as printed and pass on the ROM.
- The OCR second reader dropped one printed `↑ 41` row each in 29A and 35A; both were
  confirmed at 400 dpi.
