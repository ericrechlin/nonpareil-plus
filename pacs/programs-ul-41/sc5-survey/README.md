# HP-41 Users' Library Special Collection SC-5: Surveying

- Manual: `pacs/manuals-ul-41/hp41-ul-sc5-survey.pdf`, SHA-256
  `993c8917e2778da0297c3fb9bf4fdde03794f78c8cb5919a4b761b951a60ef33` (108 PDF pages, a scan; the text layer is OCR).
- Title as printed: "USERS' LIBRARY SPECIAL COLLECTION "SURVEYING" FOR THE HP-41, SC-5".
- Part number and date as printed: none on the cover; the contents page says "Copyright (c) Hewlett-Packard Company 1987".
- Contents: 6 programs, 01702 (page 1), 01701 (11), 01706 (31), 00886 (55), 02417 (63), 02796 (81). PDF pages 13-14, 27-34,
  51-58, 65-66, 78-84 and 96-107 are the card/barcode and keyboard-overlay pages, not listings.
- Unlike the other books, the listings are not all 82143A tape. Programs 01 and 04 are typed coding forms and 06 is a
  handwritten coding form (step numbers on the form every tenth line); 02, 03 and 05 are printer tape. Every listing is
  transcribed as printed; the forms' step numbers agree with the count of the lines read.

| NN | Program | Book pages (PDF) | Steps | SIZE | Verified by | Status |
|----|---------|------------------|-------|------|-------------|--------|
| 01 | TOPO, Topographic Surveying (01702C) | 1-10 (5-12; listing 9-10) | 105 | 005 | worked examples 1 and 3 (the 88.12 and percent shots) | ok |
| 02 | CURVE, Circular Curve Layout for Base Line or Offset Line (01701C) | 11-23 (15-27; listing 23-25) | 245 | 012 | worked examples 1-3 (prompts; needs a 41CX, 563 bytes) | ok |
| 03 | SP, Spirals (01706C) | 31-45 (35-49; listing 47-49) | 269 | 022 | worked example 1 (tape lines) | ok |
| 04 | CON, Contours (00886C) | 55-59 (59-63; listing 63) | 68 | 007 | worked example | ok |
| 05 | HC, Horizontal Curve, Spiralled or Simple (02417C) | 63-73 (67-77; listing 74-76) | 293 | 018 | worked examples 1-3 | ok |
| 06 | STADIA / ADJ, Stadia Reduction and Elevation Adjustment (02796C) | 81-91 (85-95; listing 92-94) | 295 | 2n+13 (021 for 4 points) | worked examples 1 and 2 | ok |

Programs 02, 03, 05 and 06 are over about 340 bytes, so their scripts use `model: 41cx`.

## Notes on the listings

- 03 (and 05, 02) print a text line that wraps on the tape as one line; the same for numbers wrapped across two tape
  lines (`.3046174198 E-2` is printed `.3046174` / `198 E-2`).
- 05: step 120 is printed `.135721 E-17`; the series coefficient it stands for ((pi/180)^8/685440 x 100) is
  `.125617312 E-17`. It is kept as printed. The term is far below display precision in the worked examples, so they
  cannot tell, and the check cannot either (a possible printed error in the book, not in the transcription).
- 05: the tape prints `(` and `)` as angle-bracket glyphs (`L <SP>?`); they are written `(` and `)` as the book's displays show.
- 01 step 19 is printed with a `>` having an underline (`X>Y?` or `X>=Y?`); written `X>Y?` (the step 24 form `X<=Y?` prints an
  explicit `=`). The examples cannot tell (the test is against 180).
- 04 step 50 is printed `CON.` and a trailing space cannot be seen on the form; the book's example display is
  `CON. 40.0=15.0`, so the text is `"CON. "` and the example passes.
- 06 is handwritten. Trailing spaces in `"SET SIZE "`, `"HD "`, `"DE "` and `"ELEV "` are settled by the book's displays
  (`SET SIZE 21`, `HD 1-2=?`, `ELEV 2=...`), and both worked examples reproduce the printed values. The form's text `ΣHD` prints
  as `Σ` (the display shows `?`); the angle character in `VERT∡=?` is byte 0x0D.

## Notes on the scripts

- Programs with printer output (02, 03, 05) have `module: 82143a.mod`; the emulated printer prints, so some results are
  checked as tape lines (`print:`; the tape shows the angle sign as `#`, and `(`/`)` as `#`, so 05 reads problem 1 back from
  the registers after problems 2 and 3, whose output has no parentheses).
- 02, 03: the data prints take a long time, so the script waits (`wait:`) and then checks the next prompt.
- 03: the book chains with auto-increment (`I`, 50, then `D`), which runs on until stopped; the script keys the same
  stations (5.0, 5.5, 5.6569) one at a time.
- 06: the book's R/S after each `ELEV n=` display is needed (the program halts at that AVIEW with flag 21 set).

## Known differences and printed errors

None in the worked examples. See the 05 step 120 constant above.
