# Scan crops kept as review evidence

These are crops of the pinned primary PDF (300 dpi unless noted). Each one marks
a place where the shared OCR second reader (`hp65_listing_check.py --page
--keys-first`) disagreed with the hand transcription, or where the printed
listing itself is incomplete. OCR never edits a transcription.

| Crop | Disagreement | Resolution |
| --- | --- | --- |
| `ChmE1-02A3-col3-rows20-26.png` (PDF p101, column 3) | OCR read 29 rows, shifted from row 22. | The scan shows `ABS 06`, with its `0` faintly inked; OCR dropped the row. The 30-row transcription (CODE/KEYS consistent) stands. |
| `ChmE1-06A3-col2-rows1-4.png` (PDF p108, 600 dpi) | Not OCR. The KEYS cell of column 2 row 2 (step 37) prints `g ≠ y` with no `x`; its CODE is `35 21`. | Kept verbatim and accepted via the pinned `keys_partial` record (see ../README.md). |
| `ChmE1-07A1-col2-rows1-10.png` (PDF p111, column 2) | OCR read 33 rows, shifted from row 7. | The scan shows three consecutive `↑ 41` rows (rows 6–8); OCR kept only one. Transcription stands. |
| `ChmE1-08A1-col1-rows17-23.png` (PDF p113, column 1) | OCR read 34 rows, shifted from row 20. | The scan shows `↑ 41` after `B 12`; OCR dropped it. Transcription stands. |
| `ChmE1-08A2-col1-rows1-12.png` (PDF p114, column 1) | OCR read 34 rows, shifted from row 2. | The scan shows `A 11` after `LBL 23`; OCR dropped it. Transcription stands. |

Other OCR notes:
- 02A1 column 3 rows 4 and 8: OCR read `36 01`. The scan shows `35 01`
  (`g NOP`).
- 04A2, 05A: OCR reported a 31st row in column 3. It is noise below the box;
  all 30 printed rows agree.
