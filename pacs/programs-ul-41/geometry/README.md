# HP-41 Users' Library Solutions: Geometry

- Manual: `pacs/manuals-ul-41/hp41-ul-geometry-en.pdf`
- SHA-256: `12c4e5f40a444c999a8c8a893d197df7f3855d2dd204bb6865f511701df3af5f`
- Title: HP-41 Users' Library Solutions: Geometry. Part number and date as printed on the back cover:
  00041-90084 Rev. B 6/83.
- Book page n is PDF page n + 6.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Sine Plate Solutions | 1-6 | 100 | 003 | script (inclined hole) | known difference (printed error, below); keyed check: one tool limit |
| 02 | V Notches and Long Radii | 7-13 | 111 | 006 | script (long radius, V notch) | ok |
| 03 | Internal and External Tapers | 14-22 | 155 | 005 | script (internal taper) | ok; keyed check: one tool limit |
| 04 | Points of Tangency with Circles and Arcs | 23-31 | 149 | 007 | script (arc) | ok; keyed check: tool limit |
| 05 | Line-Line Intersection | 32-37 | 82 | 007 | script | ok |
| 06 | Points on a Straight Line | 38-43 | 48 | 005 | script | ok |
| 07 | Grid of Points: Calculate All Points | 44-49 | 98 (no END printed) | 010 | script | ROM-listing check: tool limit (lowercase local label d) |
| 08 | Grid of Points: Calculate Discrete Points | 50-55 | 68 | 008 | script | ROM-listing check: tool limit (14-character text step) |
| 09 | Tangent Circle to Two Straight Lines with a Given Radius | 56-63 | 146 | 009 | script (position A) | ok; `<` `>` in the prompt as printed (see below) |
| 10 | Distance Between Lines in Space | 64-70 | 102 | 014 | script | ok |

All ten programs have a worked example, so none is formula-settled. Every example is keyed as printed
(FIX 4 and USER mode where the book sets them); the scripts all pass.

## Known differences

- 01 Sine Plate Solutions, example (page 2): the book shows X=1.0619 after the second R/S. The listing is
  transcribed as printed and, as printed, step 68 is `GTO 11` and step 78 is `XEQ 11`. With GTO at 68 the
  program ends after `THETA=59.7007`, so the second R/S gives the stack X (59.7007). The steps are almost
  certainly interchanged in the book (68 `XEQ 11`, 78 `GTO 11`: that is what a display routine called for
  THETA and then X needs); the listing keeps them as printed and the script expects 59.7007.

## Printed oddities (listings kept as printed)

- 07 prints 98 steps ending at `RTN`; no `.END.` is printed (the page ends there). The compiler adds the END.
- 02, 06, 08, 09 and 10 end with `.END.`, 01, 03, 04, 05 with `END`. The `.END.` is written `END`
  with a comment because the ROM-listing check shows END for an imported program.
- 07 prints `1 E3` (steps 12 and 20) with a space; written `1E3`.
- 09 step 12: the tape prints angle-bracket glyphs in `"WHERE(L,R,A,B)?"`; the book's example display shows parentheses. The 82143A prints the 41 characters ( and ) that way (the same happens in the High Level Math book), so the listing has parentheses and the example matches.
- 03 step 06: the text is `IN.,EX. TAPERS` (the printed line wraps after `EX.`; the book's display shows the space).

## Check status (`ul_41.py check geometry`)

Raw files current, scripts all pass. The check reports failures that come from the check tools, not from the
listings:

- `hp41_raw_keyed.py` types text through the ALPHA keyboard: a one-letter lowercase text (01 step 95 `"e"`,
  04 `"c"`) comes out uppercase, and digits inside a text (`"R1"`, `"X1"`, `"Y2"`) come out as letters. The
  ROM-listing check agrees with the listings for these lines.
- `hp41_raw_check.py` upper-cases the expected text of local labels a-e, so `GTO d` / `LBL d` (07) are reported
  although the ROM shows `GTO d` / `LBL d`.
- `hp41_raw_check.py` and the 14-character text `"GRID DIS. PTS."` (08 step 02): the ROM lists it over two lines
  and every later line is off by one. With the text shortened the other 67 lines match (checked by hand).
