# Cardiac (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-cardiac.pdf`, 64 PDF pages,
  SHA-256 `26386ea48311e2af864c6592458ad0a1cee6e8c36079d121c21599f18f022be4`.
- Title as printed (cover): "HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions / Cardiac".
- Back cover: "Reorder No. 00097-14018 Printed in U.S.A. 00097-90193".
- Date: none printed on the cover, back cover or front matter.
- Book page N is PDF page N + 4. Table of contents on PDF page 4 (book page ii).

Twelve programs. The table of contents also lists "Cardiac Program Series" (book
pages 1-2, not a program): an Adult and a Pediatric Cath Lab Example that run the
programs in sequence; where a program alone reproduces one of their values, its
script checks it too. Every listing is a printed HP-97 tape on a "97 Program
Listing" form; the scripts are hand-written for each model (`print:` lines are
on the 97 only, where they check the printed results; the 67's PRTX pause needs `wait:`).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Virtual PO2 and O2 Saturation and Content | 3-9 (7-13) | 172 | 97 | sample problems 1-2, page 6 |
| 02 | Body Surface Area for Cardio Pulmonary Programs | 10-14 (14-18) | 118 | 97 | sample problems 1-2, page 11; Adult Cath Lab Example, page 1 |
| 03 | Dye Curve Cardiac Output | 15-19 (19-23) | 85 | 97 | sample problem, page 17; Adult Cath Lab Example, page 1 |
| 04 | Fick Cardiac Output | 20-23 (24-27) | 85 | 97 | sample problem, page 21 |
| 05 | Valve Area | 24-27 (28-31) | 86 | 97 | sample problem (mitral), page 25; Adult Cath Lab Example (aortic), page 1 |
| 06 | Anatomic Shunts | 28-31 (32-35) | 63 | 97 | sample problem, page 29; Pediatric Cath Lab Example, page 2 |
| 07 | Contractility | 32-36 (36-40) | 80 | 97 | sample problem, page 34; Adult Cath Lab Example, page 1 |
| 08 | Stroke Work | 37-40 (41-44) | 81 | 97 | sample problem, page 38 |
| 09 | Ejection Fraction, Ejected Volume, Cardiac Output | 41-44 (45-48) | 75 | 97 | sample problem, page 42 |
| 10 | Calculation of Left Ventricular Functions from Angiographs | 45-49 (49-53) | 211 | 97 | sample problem (single plane and biplane), page 46 |
| 11 | Impedance Cardiac Output, Systemic and Pulmonary Resistance | 50-53 (54-57) | 82 | 97 | sample problems 1-3, page 51 |
| 12 | Basic EKG Determinations | 54-57 (58-61) | 79 | 97 | sample problem, page 55 |

## Notes

- Every example passes on both models with the book's values; the book's short
  forms are shown in the program's display mode (07's "4000" is `4000.` in DSP 0,
  08's "105" and "119.0" are `105.00` and `119.00` in FIX 2, 12's "-8" and "75"
  are `-8.` and `75.` in DSP 0).
- 03: the Sample Problem on page 17 lists the second dye value as "2"; the Solution
  keys 20, which the script uses (318.32 and 2.82 follow from it).
- 05: page 25 writes the mitral area unsigned, "1.90"; the program shows a mitral
  area negative (page 26), and page 1 gives the same example as "AREA = -1.90".
  The script expects `-1.90`.
- 05: the aortic case from page 1 uses R-R 0.92 s and the CO (5.73) left in R7
  by the mitral case, as the series does.
- 08: step 039 is printed FRC (16 44) where "tangle CO with BSA" needs INT (as in
  04 and 05); kept as printed (a `# Note:` in the listing): D does not keep the CO
  in R7. The example is not affected.
- 10: the title follows the table of contents; Program Description I reads
  "...from Angiograpic Data". The listing's SET STATUS marks only flag 0 (off).
- 11: f E toggles flag 0; set (1.00) divides the resistances by the BSA (per CI),
  clear (0.00) by CO, as page 52 says (the listing's comments at 075 and 079 both
  say "by CO"). The example toggles it twice, to 0.00.
