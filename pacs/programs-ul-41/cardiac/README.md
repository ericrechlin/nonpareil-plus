# HP-41 Users' Library Solutions: Cardiac/Pulmonary

- Manual: `pacs/manuals-ul-41/hp41-ul-cardiac-en.pdf`
- SHA-256: `c04a039291828bc2095e29fe9450c5ef813978808883088ad35b8314689c4d35`
- Title: HP-41C Users' Library Solutions: Cardiac/Pulmonary. Part number as printed on the back cover (PDF page 80):
  00041-90097, Printed in U.S.A.; no date is printed.
- Book page n is PDF page n + 6. PDF pages 81-100 are the magnetic-card sheets (not transcribed).
- Book note: program 1 needs one memory module on a plain 41C (a 41CV/41CX has the memory).

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Pulmonary Functions / Vital Capacity | 1-8 | 267 | 008 | script (male, 72 in., age 28) | ok; model 41cx (size, below); keyed check: one tool limit |
| 02 | Lung Diffusion and Arterial CO2 Normalization | 9-16 | 99 | 012 | script (DLCO x2, NORM) | ok |
| 03 | Ventilator Setup and Corrections | 17-22 | 149 | 009 | script | ok; model 41cx (size, below); step 56 as BYTES |
| 04 | Blood Chemistry I | 23-31 | 175 | 012 | script (examples 1 and 2) | ok; model 41cx (size, below); keyed check: one tool limit |
| 05 | Blood Chemistry II | 32-36 | 88 | 012 | script | ok; see known differences |
| 06 | Body Surface Area for Cardio Pulmonary Programs | 37-41 | 84 | 012 | script (examples 1 and 2) | ok |
| 07 | Cardiac Outputs | 42-49 | 152 | 012 | script (dye curve, Fick) | ok |
| 08 | Valve Area | 50-54 | 79 | 012 | script (mitral) | ok |
| 09 | Cardiac Shunts | 55-62 | 117 | 012 | script (examples 1 and 2) | ok |
| 10 | Contractility and Stroke Work | 63-70 | 157 | 012 | script (VMAX, WORK) | ok |

All ten programs have a worked example, so none is formula-settled. Every printed value in the examples is
reproduced by the programs (e.g. 91.76, 17.05, 343.50, 461.74, 650.53, 90.92, 51.31, 92.31, 1.78, 318.32, 8.33, 1.90, 30.00,
5.14, 119.00). Each listing is a transcription of the printed tape; every program ends with a printed `END`.

## Known differences (the check expects what the calculator shows)

These are differences between the typeset example display and the calculator, not listing errors:

- 01: the listing prints the texts `"% PRED"`, `"25% VC"`, `"75% VC"` with a space (read at 300 dpi); the example shows
  `%PRED=91.76`, `25%VC=1.30`; the calculator shows `% PRED=91.76`, `25% VC=1.30`.
- 05: the example shows `0.00` after `XEQ ANRB` and `PCO2=0.00?` only after A. The program falls from `LBL "ANRB"`
  into `LBL A` (steps 01-05), so the calculator shows `PCO2=0.00?` straight away.
- 04: the example prints the last display line as `HCO3-=-24.01` (typesetting); the calculator shows `HCO3-=24.01`.
- 07, 09 (Fick, example 2): the book prints the recalled prompts as `( )`. The prompts recall what example 1 left in
  the registers (07: `CaO2=-6.00?`, `CVO2=38.00?`, `VO2=63.66?`; 09: `VO2=88.00?`); the scripts expect those values.
- Long displays: `=>` checks use what the emulated 41 shows (the right end of a long text, as in 03, 05, 06, 08, 09, 10).

## Printed oddities (listings as printed)

- 03 step 56 prints ` E2` with no mantissa digit (a number made of EEX 2 only). The compiler cannot express a number with
  an empty mantissa (`bad number 'E2'`), so the line is `BYTES 1b 12` with a comment; the ROM-listing check skips BYTES lines.
  The program runs correctly (the example gives 461.74).
- Numbers with an exponent are printed `1 E2` with a space (01 step 117, 03 step 106, 04 steps 95/109/111/131,
  05 step 60, 06 step 51, 07 step 132); written as printed.
- Text steps with a trailing space the tape hides at its line wrap: 08 step 72 is `"MITRAL "` (the example shows
  `MITRAL VALVE AREA=1.90`).
- 04 step 138 is `LBL e` (key shift-E in USER mode; the example keys it as `[shift] [E]`).

## Check status

`ul_41.py check cardiac` as shipped fails on the tool side, not the listings:

- Size: the emulated 41cv (`41cv.kml`, used by `hp41_raw_check.py`) cannot import a program larger than about 340 bytes
  (`np_hp41_import_raw` fails; the loader reports "cannot import"). 01 (617 bytes), 03 (339) and 04 (344) therefore fail
  the ROM-listing check on the 41cv. The same RAW files list back as their listings on `41cx.kml` (checked by running
  `hp41_raw_check.py` with the 41cx KML: all ten programs match line for line), and the scripts of 01, 03 and 04 use
  `model: 41cx`. The other seven scripts run on the 41cv.
- `hp41_raw_keyed.py` types text through the ALPHA keyboard, so digits inside a text (`"FEV1"`, `"PO2"`) come out as
  letters: 01 step 54 and 04 step 48 are reported as mismatches (the ROM-listing check agrees with the listings).
