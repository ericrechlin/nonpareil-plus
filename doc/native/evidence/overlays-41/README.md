# HP-41 keyboard overlays: Default, Alpha, Alarm Catalog, Stopwatch

Format: [overlay-format.md](../../overlay-format.md). Source: overlay images from hp41.org (the three
photographs `Alpha.png`, `Alarm Catalog.png`, `Stopwatch.png`).

`tools/overlay_render.py` draws an overlay on the 41CX face, on the same code path as the app.

What differs from the photographs, on purpose: the images are drawn at a different aspect from the
41's keys, so legends keep their place against the keys (in key units) and their size is the
photograph's cap height scaled by the row pitch; the extended typeface is the face's Heros; the
small R000/EXIT/SST lines on the Stopwatch are as tiny as in the image. The angle sign and the
append sign on Alpha are drawn as lines (the font has neither).
The three overlays are fully legible; nothing in them was guessed.

## Other HP Modules

`diagnostic-module` is a photograph of the printed card. `plotter-module` is a photograph of a card
made by users: HP is not known to have made one for the Plotter Module. Their legends are
located by hand-set boxes tightened to the ink (the photographs' ruled
lines touch the lettering). Both are fully legible. Differences from the cards: the face's font for
the card's narrow one (a legend is never wider than the photographed word); the Diagnostic Module's
bracket boxes round the CX and CV rows are drawn as rounded rectangles; the Plotter Module's PLINT is
the module's function PLINIT, and its name, up the left side of the card, stands in the bottom line of
the keyboard ring as on the other overlays, a little smaller than theirs to stay clear of x MIN. All its legends were compared with the names in the
module (XMIN, XINC, XAXAT, PLTPRM, ANNOT and the others are in its Utility Plotting program). The
bottom-edge lettering (DEBOUNCE, 00041-60937, x MIN) sits in a break of the faceplate's frame, as on
the cards. Plotter italic x and y are the keyboard font's variable glyphs.

## 3rd Party: David Assembler, ED Keyboard, Forth, HYDRACOMP, NAVCOM, SGS Redwood Gas Calc

Traced from their PNG images (transparent key cutouts). Legends of two inks are separate words (blue then
gold, with the white slash between); words on one printed line share one size. Not reproduced or
approximated, stated plainly:
* David Assembler: the stacked X and S clipped by the card's right edge (only slivers are in the image);
  the short dash between P and Q is drawn as a line, not read as a character.
* SGS Redwood: the two-way arrows are the font's U+21C4 (the card's point the other way round); the
  bars over C2, C3 and C4 are drawn as lines placed by eye.
* HYDRACOMP: the bracket outlines are the ruled lines the tracer found plus hand-set stubs.
* Forth: the prime and double prime are drawn as short lines (the font has neither).

## 3rd Party: CCD Module

Fully transcribed (104 legends). Drawn as lines or shapes because the font lacks them: the filled
diamonds, the angle brackets, the angle sign, the T-bar glyph, the shaded block, the bar over x, and
the prime marks. The red shaded block is a flat red rectangle (the card's hatching is not reproduced).

## 3rd Party: SandMath-IV, HP-41Z Keys

Fully transcribed. Not reproduced: SandMath-IV's blue outline round the LASTx key, and the exact rounded
corners of the coloured group brackets (they are straight ruled lines found by the tracer, square at the
corners); the red tiles are flat red rectangles with the glyph in white. HP-41Z Keys: the small red
angle sign at the right edge of the first FS? row is not reproduced (a few pixels, unreadable at the
image's size); the superscript Z and the 1/z, 1/x raised legends are placed by hand-set boxes; the two
chevron icons (the R, I swap sign and the red X-Y style marks) are drawn as a stacked > and <, which is
how they read, not as a font character.

## 3rd Party: the HEPAX cards (Classic, HEXEDIT, RAMED), photographs

These are photographs of the printed cards, so legends are hand-set boxes tightened to the ink, and
the coloured rim round a card's key cutouts (blue, red, yellow) is found in the photograph and drawn as
a rounded outline round that key. Fully legible; nothing guessed. The cards' bottom-edge lettering
("ROM Editor - HEXEDIT", "RAM Editor - RAMED") sits in the break of the faceplate frame.

## 3rd Party: AECROM Program Generator, 3D-VECTOR Calculator (photographs)

AECROM: the blue glyph beside the comma on key 83's column is read as `\*\` (backslash, asterisk,
backslash) from the AECROM User's Manual p.33 keyboard drawing (PDF page 35,
literature.hpcalc.org/community/aecrom-um.pdf) and the photograph's pixels (vision-s); the manual
shows a '.' where the photograph's gold mark looks comma-shaped, so the comma is kept; the faint minus
before Q is read as a minus. 3D-VECTOR: the small stacked letters beside the keys are CONFIRMED
(vision-s) as v / = / a / ? (key 51), v / # / a / ? (61), v / # / 0 / ? (71) and v / = / 0 / ? (81),
the 0 being the digit; the V (bowtie) A icon is drawn as two
triangles; the yellow "vcalc" label is a filled patch with the word in the plate colour.

## 3rd Party: HP-16C Emulator (Classic), POWERCL - Launcher (photographs)

HP-16C Emulator: the three small rotated blue labels between the keys of the second row (they read
roughly SL, RLN and RRN) are 8 px high and turned, and are not reproduced. POWERCL: the red labels on
pale patches above the red-rimmed keys are drawn as a pale patch with the word in red; patch colour is
the photograph's cream, sampled by eye.

## 3rd Party: ZENROM MCED, ZENROM USER Alpha Keyboard (photographs)

ZENROM MCED: the light-blue key plates (frame and strip with the binary digits) are filled rounded
rectangles round the sixteen hex keys, the digits in dark blue; the vertical "ZENROM MCED" is a filled
outline of the font's glyphs, turned. ZENROM USER Alpha Keyboard: the lowercase alphabet, digits and
symbols; the append sign and the double quote are drawn as lines (the font has neither); the vertical
"ZENROM USER ALPHA KEYBOARDS" is turned glyph outlines.

## Unreadable or uncertain legends, by file (for vision-s)

| File | Not reproduced, or read with doubt |
|---|---|
| 3rd Party/David Assembler | the stacked X and S clipped by the card's right edge (slivers only); the short dash between P and Q (drawn as a line, meaning unknown) |
| 3rd Party/SGS Redwood Gas Calc | the two-way arrows are U+21C4 (the card's point the other way); bars over C2, C3, C4 placed by eye |
| 3rd Party/HP-41 Z Keys | the small red angle sign at the right edge of the FS? row; the exact shape of the stacked chevron icons |
| 3rd Party/SandMath-IV | the blue outline round the LASTx key; rounded corners of the group brackets |
| 3rd Party/HP-16C Emulator (Classic) | three small rotated blue labels in the second row (read roughly SL, RLN, RRN), 8 px high |
| 3rd Party/ZENROM - USER Alpha Keyboard | the five special glyphs above the first row of keys (they are too small and distorted to read); the mark at the bottom (key 83's column) read as a comma |
| 3rd Party/POWERCL - Launcher | none (patch colour is by eye) |
| 3rd Party/Warp Core | the small swap arrows after a, b, c, d, e and bX are drawn as two triangles; the arrows inside the turned labels x(i)y and HX-RM are drawn as < and >; the turned labels were read after straightening the photograph (AUXFAT, SAVEST, CPYBNK, GETST, SHFL, ?CASE, SELCT, RKL:, PREV, NEXT, RTN#, KYFLP, RTN?, SEL?, LASTF^, FINDX, STKT:), with SHFL and SEL? the least certain |
| 3rd Party/Formula Eval | none (chip colours by eye) |
| 3rd Party/HP-16C Emulator (Martin-McClure).pdf | none: a vector drawing, its text read exactly from the PDF (tools/pdf_runs.py); the Symbol-font arrows are U+2191 and U+2192 |
| 3rd Party/Polynomial Calculator.pdf | the integral sign (Symbol font, no glyph here) is drawn as three strokes with its lower limit 0; the double prime is two apostrophes |
| 3rd Party/Assembler Keyboard | none unread: every legend and every stacked letter was read from 2x enlargements (the stacks are placed letter by letter with the tracer's stack regions); the small `<>` in the S / <> / S / T stack beside key 83's column is drawn smaller than the card's (it is two characters) and the faint `=` signs in the A=, B=A, C=, R=, ?P=Q stacks sit where the card has them to within a pixel or two |
| 3rd Party/SandMath | the blue and red group bracket outlines (rounded ruled lines) are not drawn; the integral sign beside key 62 (x over y) is three strokes; the five red tiles are flat red rectangles with a white glyph; the small subscript r of x=y,r? is a separate word; the tiny red marks after F? and I? are read as F? and I? |
| 3rd Party/SandMath-2 | the small red marks between the bottom row's keys (two near key 83's column and a '!?' near key 84) are too small to read and are left out; the three grey group outlines are drawn as rounded rectangles; hyp'' (hyp with a double prime) and RCL# are label patches; GCD, ST<>Σ and FLOOR sit in the frame break like the card's bottom row |
| 3rd Party/SandMatrix | the blue legend after the Sigma at the top of the fifth column, read ΣIJJI (small, the bars could be |IJ|); the gold stack beside key 31's neighbour read M L I E (as it appears, meaning unknown) |
| 3rd Party/PolynROM | the hyphen in TOT-NT, the faint mark after EV3X3, the third mark of the green PF>X stack (read as >), the slash tucked under the L of the L/RX stack, the dash in P-P; the card is dim, so the green stacks' letter positions are from the key pitch rather than the ink |
| 3rd Party/Auto-Complete XEQ+ | the colour of the dash pair in `CHR$ + / --` (the slash is gold, the dashes read blue); the underscores after `↑:` on the bottom-left key are two faint lines drawn by hand |
| Other HP Modules/Diagnostic Module, Plotter Module | none |

## 3rd Party: Formula Eval (photograph)

Orange and light-blue label chips are filled rectangles with dark text; the card is photographed at an
angle, so the chips' positions follow each key. Fully legible. (Added to the unreadable table: none.)

## 3rd Party: Warp Core (photograph)

Gold, green, red and blue legends; the blue ones along the keys are turned 90 degrees and are set as
glyph outlines. The red and blue key rims are drawn round the keys.

## 3rd Party: the two PDFs (vector drawings)

HP-16C Emulator (Martin-McClure) and Polynomial Calculator are Illustrator drawings with live text.
tools/pdf_runs.py reads each legend from the PDF with pdfminer: its exact text, ink and direction, in
runs of one ink; the picture is only used to find the key cutouts and their coloured rims (the PDF is
rasterised at 288 dpi with pdftoppm). So these two are exact, not read by eye. The beside-pdf renders
show the overlay on the 41's face beside the PDF's own raster.

## 3rd Party: Assembler Keyboard (photograph)

The card with the mnemonic names in gold and, beside the keys, the stacked blue letters and the red
shifted names (R<, M, MS, S&X, P-Q, R, XS). A new tracer region type, a legend starting with `|`
(for example `|W R I T`), places a stack letter by letter: one token per ink blob, top to bottom.

## 3rd Party: SandMath, SandMath-2 (photographs)

The two SandMath cards, read from 2x enlargements: every gold legend, blue letter and the stacks beside the
keys. Green H prefixes (HSIN, HCOS, HTAN) are faint and are found at a lower ink threshold (a region
text starting with `~`); the cutout boxes ignore lettering that touches them.
## 3rd Party: SandMatrix (photograph)

Blue legends on the keys, gold ones beside them; most of the gold ones are stacks of single letters (MPWR, SWAP, ?IJA,
MPOL, MNME?, PIV, MLIE, SQR?, MIN, I#J?, IJ=A, R>R?, MSR+, MRR+, LU?, MSC+, MRC+) and two of them hold a stacked
< > pair (I<>J, C<>C), each letter set upright one under the other as the card has them. The superscript M of e^M is a
small M (the font has no U+1D39). MSC+ stands against its key's cutout, which the tracer merged with the letters,
so its four letters are `text` lines in the source's extra. The yellow ΣM: chip (blue text) over the first key and the
blue rim round that key are drawn by hand; the yellow frame follows the card.

## 3rd Party: PolynROM (photograph)

A dim photograph of a black card with no printed frame: red (the PP3 family and ΣDST:), blue (the key names), gold
(ASN, LBL, ISG, CAT+, the title) and green (the stacked second names, read letter by letter after contrast
stretching) legends. The blue rim round the first key and the green and red rims round the next row's first
two keys are drawn from the photograph. Every legend was legible; the doubtful marks are listed in the table.

## 3rd Party: Auto-Complete XEQ+ (photograph)

Gold legends are the characters typed by the keys, set in quotation marks as printed ("a" ... "e", "Σ", "%", "#",
"<", ">", "0" ... "9", "*"); blue legends are the function names (XEQ / ASN, INFO, SST / BST, CHR$ + / --, PG:_, NULL, PG-,
PG+, ↑:_ _, LASTF^, R/S) and the title. The card has no printed frame, so the frame takes the plate colour. The nine
blue rims round the cutouts (keys 32, 34, 35, 41, 51, 61, 81, 83, 84) are drawn from the photograph.
