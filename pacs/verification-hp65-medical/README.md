# HP-65 Medical Pac 1 — inventory, verified and excluded programs

**27 numbered programs, 38 listed sides** (01, 03, 06 and 07 have three cards;
02, 09 and 10 two). `inventory.json` records every title, instruction page,
listing page and side title; its `verification_status` is the source of truth
for counts.

Primary source: HP's *HP-65 Medical Pac 1*,
https://literature.hpcalc.org/community/hp65-pac-medical-en.pdf, 18,040,562
bytes, SHA256 `01d4c57905f8e42cb132e9166a6e9857d1dfa37ab068be8c81e194bdf75454b9`
(pinned in `tools/fetch_pac_manuals.py`). PDF page = printed page + 2;
listings are printed pp84–121, one page per card side headed `Med 1-NNA[k]`
(side IDs `Med1-NNA[k]`), in **CODE | KEYS** order, every page 35/35/30 rows.
No archived program bytes are known for this pac.

Method: as for Stat Pac 1/2 (`tools/hp65_listing_check.py`,
`tools/hp65_manual_pac.py`; see `../verification-hp65-stat1/README.md`).
Printed KEYS `↑` is transcribed `ENTER`. **OCR second reader:** this scan is
black-and-white, and the shared `--page` reader only finds orange listing
boxes, so it returns nothing here. `review/ocr_bw.py` (pac-local, navigation
only) finds the black boxes and runs tesseract on each CODE column; its output
is in each batch log (`BW-OCR` lines). Every disagreement was re-read on the
scan; see `review/README.md`.

## Verified programs (1–14)

| Program | Sides (printed p) / exported steps | Published example (p) | Exact ROM displays |
| --- | --- | --- | --- |
| 01 Weight conversions | 01A1 (84) 70; 01A2 (85) 74; 01A3 (86) 86 | 7 dr avdp → mg; 4.39 lb troy → kg (11) | 7.00, 12402.92; 4.39, 1.64 |
| 02 Length conversions | 02A1 (87) 62; 02A2 (88) 59 | 3 m → ft; 1.23 yd → cm (14) | 3.00, 9.84; 1.23, 112.47 |
| 03 Volume conversions | 03A1 (89) 81; 03A2 (90) 84; 03A3 (91) 81 | 4 US fl oz → fl dr; 6.31 l → Br pt (17) | 4.00, 32.00; 6.31, 11.10 |
| 04 English-metric conversions | 04A (92) 54 | 70 in; 103 °F; 4 kg (20) | 177.80; 39.44; 8.80 (inputs echoed) |
| 05 Master patient identification | 05A (93) 84 | 69.2 in, 142 lb, 45 y, male (23) | 175.77, −69.20, 64.55, −142.00, 45.00, 1.00 |
| 06 Male vital capacity | 06A1 (94) 97; 06A2 (95) 84; 06A3 (96) 59 | male 6 ft, 28 y (28) | 182.88, 28.00, 91.77, 5.67; 92.75, 2.16; 1.30, 3.90, 4.33, 95.50, 4.54 |
| 07 Female vital capacity | 07A1 (97) 99; 07A2 (98) 95; 07A3 (99) 70 | female 5 ft, 28 y (32) | 152.40, 28.00, 89.98, 3.33; 88.00, 1.36; 0.75, 2.25, 1.00, 2.50, 72.07, 3.47 |
| 08 Lung diffusion | 08A (100) 41 | He 10 %, 8 %, CO .159 %, 10 s, 4930 ml (35) | DLCO 17.05 |
| 09 Respiratory gas conversions | 09A1 (101) 79; 09A2 (102) 89 | 4.3 l BTPS→STPD; 4.81 l ATPS at 83 °F → BTPS (38) | 3.47; PH₂O 28.94, 5.07 |
| 11 PaCO₂ normalization (Suwa) | 11A (105) 55 | 50 kg, 25 mmHg, 900 ml, 25 ml (43) | DSadd 343.50 |
| 12 Blood acid-base status | 12A (106) 100 | PCO₂ 45, pH 7.35, Hgb 16 (45) | 16.00, TCO₂ 25.39, BE −1.36, RCL 8 24.01 |
| 13 Virtual PO₂ | 13A (107) 93 | PO₂ 75, PCO₂ 45, pH 7.35, BT 40 (47) | VPO₂ 59.71 |
| 14 O₂ saturation and content | 14A (108) 93 | PO₂ 75, Hgb 16 (50) | SAT 95.08, content 20.62 |

Notes. Conversion programs 01–03 chain cards exactly as the step tables say
(units key on the first card, then `E` and the units key on the target card).
Program 03's printed "32" is the FIX 2 display 32.00. Program 05 follows the
p23 example literally: Master ID card, W/PRGM, the 15 printed data keystrokes,
record a blank card in W/PRGM (`save`), then load that Patient ID card in RUN
(`reload`) and press A, B, B, C, C, D, E. Program 06/07's FEF card shows the
25 %/75 % VC values (printed "1.3 l" etc.) as 1.30/3.90 and 0.75/2.25;
program 07's printed "time from spirogram = 1.0 sec" after C is asserted as
1.00. Program 12's `[HCO₃⁻]` is recalled with the printed `RCL 8`. Program 09
example 2's °C display after A and the "if stored" prompts in 12–14 are not
printed and not asserted. The multi-program cath-lab/ICU examples of the
introduction (pp6–8) are not used.

## Excluded

| Program | Why | Evidence |
| --- | --- | --- |
| 10 Ventilator setup (2 cards) | **Printed listing incomplete:** p103 (10A1) column 2 row 35 (step 70) prints CODE `83` but its KEYS cell is empty — a 600 dpi crop shows no `•` glyph, while the `•` glyphs elsewhere on the page are clear. The transcription keeps both columns verbatim (`83 |`), so the CODE/KEYS check reports exactly this one recorded conflict and the shared tool cannot admit it without inventing an unprinted KEYS glyph. **Diagnostic only:** keying the printed CODE column (both cards) reproduces all three printed p41 values (TV basal 462.15, corrected 487.15, RAD 2 final 450.86). Needs an integrator decision (accept the CODE column alone for a missing KEYS glyph, as root did for EE2-18A's blank row on behavioural evidence). Not repaired. | `logs/Med1-10A1-keys-blank-probe.log`, `review/Med1-10A1-col2-row35.png`, `Med1-10A.examples`, transcriptions (hashes and the recorded conflict in `inventory.json`) |

Programs 15–27: see inventory status (assigned to a second reader).

## Reproduce

```sh
python3 tools/hp65_listing_check.py pacs/verification-hp65-medical/transcriptions/<side>.transcription.txt
pdftoppm -r 300 -f <printed+2> -l <printed+2> -png <65-medical.pdf> p
python3 -I pacs/verification-hp65-medical/review/ocr_bw.py p-<page>.png pacs/verification-hp65-medical/transcriptions/<side>.transcription.txt
python3 tools/hp65_manual_pac.py verify medical build/hp65-medical <65.kml> --manual <65-medical.pdf>
```

Logs of each admitted batch are in `logs/` (programs-01-04, -05-07, -08-09, -11-14).

## Program 10: printed KEYS cell missing (accepted, keys_missing record)

On p103 (Med1-10A1), column 2 row 35 (step 70) prints CODE `83` (decimal point), but its
KEYS cell is empty: the 600 dpi crop `review/Med1-10A1-col2-row35.png` shows no `•` glyph.
This is not a CODE/KEYS conflict like Navigation 04 or EE2-10. CODE is the printed
instruction, and only its redundant cross-check glyph is absent.

CODE alone is accepted for this step, via a narrow shared-tool affordance:
- The transcription writes the step as `83 | KEYS-MISSING`.
- `hp65_listing_check.py` still decodes the CODE and reports the finding.
- `hp65_manual_pac.py` accepts that finding only through the program's `keys_missing`
  record (side, printed page, step, code, crop and crop SHA-256). The crop is re-hashed on
  every run, and each use is printed by trial/admit/verify.

The program was admitted through the normal ROM write and the p41 published examples
(462.15, 487.15, 450.86; `logs/program-10-keys-missing-admit.log`).
`logs/Med1-10A1-step70-trace.log` (tests/hp65_step_trace.c) shows step 70 executing during D
(→TVbas), immediately before the 462.15 assertion. The earlier exclusion probe,
`logs/Med1-10A1-keys-blank-probe.log`, is kept.

## Programs 15-27 (second reader; admitted on the label-search-fixed core)

All 13 single-card programs are verified (printed pp109-121). The batch log is
`logs/programs-15-27.log`, and the reader's trial log is `logs/programs-15-27-trial.log`.
Pac total: 27/27 programs, 38/38 sides, 35 published examples, 218 exact ROM
assertions on written and packaged cards. The admission and verify runs used the
core with in-program label calls searching from the top of memory. The static scan
`tools/hp65_label_search_scan.py` finds no Medical program affected by that rule.

- The shared `--page` OCR finds no boxes on this black-and-white scan. The pac-local
  reading aid `review/ocr_bw.py` was the second reader, and every disagreement
  (dropped rows or one digit, in 16A, 20A, 22A, 25A, 26A and 27A) was checked against
  a 600 dpi crop kept in `review/`.
- Examples run on fresh memory, so the optional "recall if stored" steps are skipped.
  Intermediate displays the manual only describes are not asserted. 23's R/S shows SV
  again and 25's E alternates, both as the text describes. 26 sets DSP .0 itself.
