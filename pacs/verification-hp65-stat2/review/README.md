# Scan crops kept as review evidence

Crops from the pinned primary PDF (300 dpi, `pdftoppm`) kept where the OCR
second reader disagreed with the hand transcription and the scan settled it.

| Crop | Disagreement | Resolution |
| --- | --- | --- |
| `Stat2-13A1-col2-rows17-26.png` (PDF p144, column 2) | OCR read 34 rows in column 2 and shifted from row 19 (`41` missing). | The scan shows `↑ 41` between `STO 2 33 02` and `x 71`; the transcription (35 rows, CODE/KEYS consistent) stands. OCR dropped the lone `41` line. |
| `Stat2-14A3-col1-rows1-17.png` (PDF p148, column 1) | OCR read 33 rows and shifted from row 2. | The scan shows `A 11` at rows 2, 8 and 14 (three `LBL A` routines); OCR dropped the rows 2 and 14 `11`s. The 35-row transcription (CODE/KEYS consistent) stands. |
| `Stat2-29A-col1-rows1-6.png` (PDF p163, column 1) | OCR read 34 rows, shifted from row 2. | The scan shows `A 11` at row 2 under `LBL 23`; OCR dropped the lone `11` again. Transcription stands. |

Separately, the first hand reading of Stat2-13A2 repeated a `÷ 81` at the
bottom of column 1 (36 rows). Both detectors flagged it (shape 36≠35 and an
OCR shift from row 17); the scan shows a single `÷` heading column 2, and the
transcription was corrected before any ROM run.
