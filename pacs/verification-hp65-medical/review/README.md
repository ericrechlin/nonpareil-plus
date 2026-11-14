# Scan crops kept as review evidence

Crops from the pinned primary PDF kept where the OCR second reader disagreed
with the hand transcription, or where the scan itself is incomplete.

The Medical Pac scan is black-and-white, so `tools/hp65_listing_check.py
--page` (which locates orange listing rules) finds no boxes. `ocr_bw.py` here is
a pac-local navigation-only replacement: it finds the black CODE|KEYS boxes on
a 300 dpi render and has tesseract read each CODE column. It never edits a
transcription. Its box finder sometimes clips the last row or two of a column
(reported as `OCR None`/garbage at the bottom); those were checked by row count
on the scan.

| Crop | Disagreement | Resolution |
| --- | --- | --- |
| `Med1-03A2-col1-rows14-20.png` (PDF p92, column 1) | OCR read 34 rows, shifted from row 18. | The scan shows `22 GTO`, `01 1`, `23 LBL`; OCR dropped the lone `01`. The 35-row transcription (CODE/KEYS consistent) stands. |
| `Med1-05A-col1-rows26-30.png` (PDF p95, column 1) | OCR read 34 rows, shifted from row 29. | The scan shows `04 4`, `71 x`, `33 05 STO 5`; OCR dropped `71`. Transcription stands. |
| `Med1-06A3-col2-rows1-24.png` (PDF p98, column 2) | OCR read 32 rows. | The scan shows `41 ↑` (row 3), `71 x` after `RCL 5` (row 8) and `71 x` before `R/S` (row 21); OCR dropped all three. Transcription stands. |
| `Med1-10A1-col2-row35.png` (PDF p105, 600 dpi) | Not OCR: the KEYS cell of column 2 row 35 (step 70) is empty while its CODE reads `83`. | Kept verbatim (`83 |`); program 10 excluded as a printed-listing conflict (see ../README.md). |
