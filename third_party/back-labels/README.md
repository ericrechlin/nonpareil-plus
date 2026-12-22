# Eric Rechlin's Voyager back-label drawings

Rear faceplate SVG files for the 10C, 11C, 15C and 16C, drawn by Eric Rechlin.
The files are kept here unchanged; checksums are in `SHA256SUMS`.

## License

By Eric Rechlin. The drawings are free for anyone to use for documenting HP
calculators.

| File | Label | Used for |
|---|---|---|
| `10C Back.svg` | HP-10C | 10C |
| `11C Back.svg` | HP-11C | 11C |
| `15C Back.svg` | HP-15C | 15C, 15C-192 |
| `16C Back.svg` | HP-16C | 16C, 16C-EXTENDED |

The drawings are Inkscape files imported from PDF: lettering is outlined
(Helvetica), with six live `<text>` digits in Helvetica LT Std Bold in the
10C, 11C and 15C error tables. `tools/back_art.py` reduces each drawing to
filled paths for the core (`native/back_art.c`): transforms applied, strokes
turned into outlines with the drawing's own caps, joins and dashes, the PDF
page clip paths dropped after checking each holds everything it clips, and
the live digits set in TeX Gyre Heros Bold. `tools/back_art.py preview DIR`
renders both the reduced paths and the drawing with cairo's own strokes for
comparison. The 12C, of which there was no photograph, is drawn in the same pattern
(`native/back_labels/`).

## The 16C label checked

The bit-shifting diagrams were checked. The drawing agrees
with the HP-16C Owner's Handbook (00016-90001) everywhere:

- SL, SR (p. 46), ASR (p. 47), RL, RR (p. 48), RLC, RRC (p. 49): the bit
  paths, the carry box and the 0 entering are as in the handbook's figures.
- C and G columns: Appendix A, "Functions That Affect Flags" (p. 98), row by
  row; the label's "o" for DBL× and DBL÷ is the handbook's "0 = always
  clears".
- Error 0-6 (pp. 96-97) and the SF flags 3-5.

The label shows the single-bit operations only; RLn, RRn, RLCn, RRCn, LJ and
MASKL/MASKR have no diagram on it (the error-2 row covers their limits).
`tests/hp16c_back_label.c` keys every diagram and table row on the emulated
HP-16C ROM; all 27 cases match.
