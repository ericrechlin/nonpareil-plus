# Graphics (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-graphics-en.pdf
  (item https://literature.hpcalc.org/items/1080), 132 PDF pages, 45,730,852 bytes,
  SHA-256 `ebf3c7d913aa4fb1bdc09b8e0d1603a1139f5de68f8c179a2f06564ee45942c3`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Graphics".
- Back cover: "00075-90221 Printed in U.S.A.", reorder no. 00075-13016; undated. The
  listings are dated February 1983 (line plot), March 1983 (bar plot) and May 1983
  (pie plot).
- Book page N is PDF page N + 4. Table of contents on PDF page 4.
- Author, as the table of contents names him: Tom Menshik. The line and bar
  plot programs are "based on original code by Tom Menshik"; the pie plot is
  "code by Tom Menshik".

Three packages of two programs each: an edit program that writes a data file
of titles, scales and data, and a plot program that reads the file and draws
the chart on an HP 7470A plotter, in HP-GL. The file names are the book's
(`run "ledit"` and so on).

The listings are printed by an HP-75 printer, 38 characters a row (BPLOT's
72), the line number at the start of the row and a long line continuing at the
start of the next; each was read from the scan by eye and its spacing counted
cell by cell on the page image. No disc copy was available to cross-check: the
transcription rests on the scan, the spacing check, the worked examples and the
plots.

| NN | Title | File | Lines | Listing book pages (PDF) | Example book pages (PDF) | Verification |
|----|-------|------|-------|--------------------------|--------------------------|--------------|
| 01 | Line Plot File Creation | LEDIT | 200 | 33-38 (37-42) | 2-4 (6-8) | the sample's file LINEDATA: titles, scales, two lines with their legends, line types, pens and points; reopened as an old file and edited; its catalog line (1021 bytes) as printed |
| 02 | Line Plot | LPLOT | 172 | 39-43 (43-47) | 2-5 (6-9) | LEDIT's sample, then LPLOT on LINEDATA (1036 bytes, as printed): the plot compared with the printed one (PDF 9) |
| 03 | Bar Plot File Creation | BEDIT | 207 | 78-83 (82-87) | 45-48 (49-52) | the sample's file BARDATA: titles, scale, 4 bars in 3 levels, reopened, retitled and given a lower legend; its catalog line (370 bytes) as printed |
| 04 | Bar Plot | BPLOT | 233 | 84-88 (88-92) | 45-51 (49-55) | BEDIT's sample, then BPLOT on BARDATA (384 bytes, as printed), grouped and stacked: both plots compared with the printed ones (PDF 53 and 54) |
| 05 | Pie Plot File Creation | PEDIT | 238 | 111-116 (115-120) | 90-91 (94-95) | the sample's file PDATA: titles and six slices, a slice corrected (its old label, value and hatch type shown); its last answer, Plot Y/N? y, runs PPLOT, which is not in memory here: PEDIT stops with its own ERR 55 UNABLE TO RUN |
| 06 | Pie Plot | PPLOT | 314 | 117-123 (121-127) | 90-93 (94-97) | PEDIT's sample with PPLOT in memory, so PEDIT runs it as in the book (PDATA 217 bytes, as printed): the plot compared with the printed one (PDF 97) |

Each package's two programs and its data file fit together in an HP-75C's
memory, as the book's samples assume.

## The plotter

The plot programs send HP-GL with PRINT to the PRINTER IS device: the book has
the HP 7470A on the HP-IL loop, assigned a device code and made the PRINTER IS
device. In the examples the HP-75's DOSLINK stands in for it: the script
answers ASSIGN IO with DL, types `PRINTER IS ':DL'`, runs the book's sample,
and compares what DOSLINK received with the file beside the script
(`02 Line Plot.hpgl`, `04 Bar Plot.hpgl`, `06 Pie Plot.hpgl`). Each of those
files was first drawn as a 7470A would draw it and compared with the plot the
book prints: the same axes, ticks, labels, data points, bars, slices, hatching
and pen changes. The differences are the book's, below.

In Nonpareil+ the same works with DOSLINK on the loop: `ASSIGN IO` (DOSLINK's
answer DL), `PRINTER IS ':DL'`, run the plot program, and DOSLINK's output file
holds the plot in HP-GL, for an HP-GL viewer or a plotter. `PRINTER IS *`
puts printing back on the display.

## Not as printed

- **PEDIT, line 1930.** Printed `PUT ' '` with one character inside the quotes
  that does not print; the book's annotation says it is CHR$(136), the I/R key
  (it puts the value prompts into insert mode, ahead of the default " %"). That
  character cannot be typed as text, so the line is `PUT CHR$(136)`, which does
  the same; the entry's note says so.

## Notes

- **The printed plots have no lower legends.** Each sample enters lower legends
  ("(first line)", "(first set)" and so on) before plotting, and the programs
  plot them, but none of the printed line and bar plots shows them: the plots
  were probably made from the file before that edit.
- **The printed pie plot** labels slice 3 "Slice #4 - 17 %"; the sample types
  "Slice #3 -", and the plot here says so.
- **PPLOT's size.** The sample's catalog shows PPLOT as 5770 bytes; this
  listing is 5422, with no gaps in its numbering. The sample probably ran a
  slightly different version; the plot is the same.
- **Line types.** LPLOT sends `LT7` for the book's solid line 2. The 7470A's
  line types are 0 to 6, and it ignores an `LT` it does not know, so the line
  stays solid, as printed.
- **Displays the book prints differently:** the bar sample's "Level 1, bar 1: 0",
  "Plot speed (f/m/s) ? s" and "Edit bar data (y/n/q) n" are "Level 1, bar 1? 0",
  "Plot speed (f/m/s)? s" and "Edit bar data (y/n/q)? n" on the HP-75. The pie
  sample's "Main title:" is "Main Title: ".
- **Prose typos:** "Edit TitlesY/N?", "procedes", and "between 1 10" (pie
  instructions, step NEW 7).
- **Comments as printed:** BEDIT line 830 says `! Set error trap.` for a GOSUB
  to the routine that clears the display, and BPLOT has "Rignt" (line 200) and
  "heigt" (line 1870). LEDIT's line 30 says HP-75C, the others HP-75.
