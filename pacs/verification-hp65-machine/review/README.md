# Scan review notes (Machine Design Pac 1, programs 1–17)

The scan is in colour with orange listing boxes, so the shared OCR second
reader (`tools/hp65_listing_check.py --page N --keys-first`) works on most
pages. On PDF pp197 (10A2) and 201 (14A) the middle rule of one box is too
faint for its threshold and it stops with "unexpected vertical rules";
`ocr_orange.py` here repeats the same reading with a lower rule threshold
(navigation only, never a source). Both pages: 0 disagreements.

| Side | OCR disagreement | Resolution on the scan |
| --- | --- | --- |
| 04A2 (PDF p188) | column 2 row 35: OCR `11`, transcription `71` | The scan prints `x` / `71` (CODE/KEYS consistent); OCR misread. |
| 08A (PDF p192) | column 2 from row 20: OCR read 34 rows, shifted | `MD1-08A-col2-rows18-25.png`: the scan shows `RCL` / `34` alone on row 20, then `9` / `09`; OCR dropped the lone `34`. Transcription stands. |
| 03A, 04A1, 04A2, 09A1 | OCR column lengths 36 or 31 | Extra trailing OCR line below the last row; every printed row agrees. |

Printed CODE/KEYS conflicts (not OCR issues) are documented with 400 dpi
crops in `../logs/` (03A step 76, 04A1 step 34).
