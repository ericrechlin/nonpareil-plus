# HP-67/97 cards drawn as vector art

The vector artwork reproduces the magnetic cards printed in the original manuals.

Windows, the web and Android fit the complete card to the holder using
`np_card_vector_inserted`. The HP-65 and HP-67 retaining lip overlaps the upper
edge. The HP-97 exposes the whole outline, including the code squares (printed
white along the top edge) and both write-protect corners. A pre-programmed HP-65 card has one clipped corner. HP-67/97 application cards
have two. User media retain their per-track protection flags. The faceplate is visible through the cuts. Clicking (or tapping) the card switches it between its diagram and its
labels as text; one setting, "Card pictures", controls the initial view. Reference scans document the source of the drawings. A card with no drawing shows its text and does not switch. A side's
drawing reaches the apps as `<card file>.vector` beside its card data
(tools/card_pac_assets.py), once its transcription is finished.

## What is drawn, and from what

- **The card template** ([native/card_vector.c](../../native/card_vector.c)): the
  black stock, badge, title, printed ID and label rows. Physical cards give the
  corner shapes and the yellow ink for HP-67/97 printing. The cuts meet the edges
  at 45 degrees with rounded joins. The HP-65 has a cut at the upper left and three
  rounded corners. The HP-67/97 also has a cut at the lower right.
  Text placement uses the card dimensions measured in the manuals:
  - title cap band 0.217–0.390 of the height, centered at 0.36 of the width;
  - printed ID left-aligned at 0.769 of the width, in yellow;
  - yellow (f) row ink 0.52–0.66 of the height, white key row 0.77–0.91;
  - key columns at 0.142 + 0.172·k of the width;
  - template aspect 6.19:1, as measured on the manuals' pictures.

  The card itself is 71 × 11 mm, 6.45:1 (`NP_CARD_VECTOR_ASPECT`), so it is drawn
  that much shorter than the template. The difference comes out of one blank gap
  of stock, the one between what is printed along the top edge (the code squares) and
  the first line of text; nothing printed changes size, and the corners keep their
  shapes. A reversible card loses it between its turned row and its title, and a
  blank card in the middle of its writing area.
- **The HP badge**: the HP logo turned a quarter turn, as the cards print it: the
  card emblem (third_party/emblems/hp-emblem-card.svg, U+E000 in the cards' font),
  "hp" between two outlined fields. The HP-65 badge faces the nearest end of the
  card. The SVG strokes the
  fields; tools/hp_logo.py turns the strokes into filled outlines for the font.
- **Lettering**: TeX Gyre Heros Bold, as the faces use. HP's filled-triangle →
  and ↑ come from the keycap glyphs. DejaVu Sans Condensed Bold supplies what
  Heros lacks (such as ⋯). The large Standard Pac arrow (➔) and the paired
  triangles (`⇔` in the source) are drawn as shapes.
  [native/card_fonts.c](../../native/card_fonts.c) is made by
  tools/subset_card_fonts.py.
- **Per side, transcribed** (`<collection>.cards`): the title, the printed ID and
  the labels, as printed. Two spaces mark a wide gap, and the markup is
  `_{sub}`, `^{sup}`, `\bar{}`, `\vec{}` and `\hat{}`.
  A white (n row) label of two lines separates them with `\\`: its first line is
  drawn on the gold row's line, in white (a hand-lettered card's `New\\Moon`).
- **The code squares** ([native/card_vector.h](../../native/card_vector.h)): the white squares
  along an HP-67/97 card's top edge print the card's code, N = 40 × pac + card. A start square
  comes first, then N's units, tens and hundreds digits in BCD, least significant bit on the
  left, in 13 places at 0.0897 + 0.04272·k of the width, each 0.0116 wide. Each side gives
  `pac:` and `card:`, and the renderer draws the squares from them:

  | pac | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
  |---|---|---|---|---|---|---|---|---|---|---|---|
  | | Standard | Statistics | Math | Electrical Engineering | Business Decisions | Mechanical Engineering | Clinical Lab | Surveying | Games | Civil Engineering | Navigation |

  `card` counts the pac's printed cards from 1, the A1 and A2 of a program separately, in the
  pac's own order: GA1-07A is Games card 8 (N 328), after GA1-06A1 and A2, and Navigation's
  NAV-08A2 to A7 are 9 to 14, before NAV-08A1. The scheme was read off all 485 scanned sides;
  `tools/card_vector.py codes` checks every `pac:` and `card:` line, and `measure` and `check`
  read each scan's squares and fail when they print another code. HP-65 entries with
  a known number give it directly as `code:`. The boxes use the same digit and bit
  order, with the smaller size and slightly different spacing of the HP-65 stock.
  The Users' Library cards carry codes where a book reprints one of HP's own pac
  cards, using that card's `pac:` and `card:` (pacs/programs-ul-6797/README.md).
- **Per side, measured on the scan** (tools/card_vector.py measure):
  - labels printed as drawings can be traced into filled paths. These use
    marching squares at twice the extraction scale and are filled in the row's ink.
  - `diagram:` selects a hand-drawn vector figure from the diagram generators.
    Its overlapping strokes use a nonzero winding fill. Letters and formulas
    inside these diagrams use the same fonts and markup as the key labels.
    A generated `legend: COLOR X BASELINE CAP TEXT` places them in card units,
    measured from the upper-left corner before the template's top gap is reduced.
    A legend starting with `legend: graphic` belongs to the preceding path and
    moves together with it when the holder has to reposition the figure.

## Checks

- **CTest `card-vector-scans`** (tools/test_card_vector.py) measures every finished,
  scanned HP-67/97 card against its scan's card-art anchors:
  - a label wherever the card prints one, and nowhere else;
  - each label within a quarter key pitch of the printed one;
  - the ID at the template's place, and the title clear of it;
  - contrast of at least 4.5:1.

  A label moved one key over is planted, and it must fail.
- `python3 tools/card_vector.py check` checks that the measured lines are current. It needs the
  pinned manuals and about 35 minutes of CPU, so it is started by hand, after a change to these files.

## The HP-65 card

`template: hp65` blocks (pacs/card-vector/cards-hp65-*.cards) draw the HP-65's card
as measured on the 507 HP-65 manual card images, in the real card's colors: white
printing on a black card (the manuals print the cards inverted, black on white),
a rounded outline with a chamfered upper-left corner, one row of A-E
labels at 0.147 + 0.1705·k of the width (one line, or two broken by `\\`), boxed
labels (`\box{}`), the printed ID (larger, right-aligned), the title (one or two
lines), the `*` some cards print left of A (`star: yes`), the short name printed
down the right edge (`edge:`), and every arrow as the heavy one (a label that is only an arrow or an operator
large). Measured per
side: which end carries the HP badge (left on cards with an edge name, right on the
others), the title's center and the ID's right edge (`badge:`, `title-center:`,
`id-right:`). Use `edge-center: yes` for an edge legend centered vertically on
the physical card and `label-room:` for a wider label where neighboring columns are
empty, in 1/10000 of the card width. In a card band the HP-65 columns keep the black card. A blank HP-65
card keeps its light writing surface.

## The scans

Every scan these cards are drawn and measured from is a page of a pinned manual:
the 13 HP-67/97 manuals and the 16 HP-65 manuals in
`tools/fetch_pac_manuals.py`, each with its URL and SHA-256. They are gitignored;
on a fresh machine `python3 tools/fetch_pac_manuals.py` downloads and verifies all
of them (`tools/card_vector.py check` and the card-art build need them).

## Transcribing a side

`tools/card_vector.py draft COLLECTION` starts every side not yet transcribed from
the catalog (its A-E labels, with arrows as printed, and its title) and the card-art
inventory (the printed ID as read from the scan), marked `status: draft`. Drafts are
not staged for the apps. To finish one:

1. `tools/card_vector.py sheets DIR COLLECTION` draws each draft side's scan above
   its drawing, five to a sheet.
2. Correct the block until the drawing says what the scan says:
   - `id:` and `title:` as printed, in the card's case (`title-color: gold` for a
     title printed in yellow; `\\` where a title is printed on two lines);
   - `turned:` a line printed upside down along the bottom edge, where the white row stands: a two-way
     card's other legend, read with the card turned (the Users' Library thermal-07's card 2);
   - `f:` the yellow row and `n:` the white row, A-E separated by `|`, an empty field
     where the card prints nothing;
   - two spaces where the card prints a wide gap, `➔` where it prints the large
     arrow, and `_{}` `^{}` `\bar{}` `\vec{}` `\hat{}` `\dot{}` `\ddot{}` for what is set
     that way; `\frac{a}{b}` for a stacked fraction, `\stack{a}{b}` for stacked limits,
     `\box{}` for boxed text, `\key{R/S}` for a small keycap (STAT 2-12A3), `\mid{x}` before an HP-65 label for a mark printed above and between two columns (EE 1-07A1's △→Y), `\big{}` for a symbol printed large, `⇆` for the SD-12B
     yellow-over-white arrow pair, and `⇔` for the two outlined triangles sharing a vertical side;
   - HP-65 sources show `\var{E}`, `\var{x}`, `\var{y}` and `\var{z}` in bold italic serif,
     `\raise{}` for a small, slightly raised exponent, and `\small{}` and `\large{}` for smaller or larger type
     on the same baseline. Use `▵` for a thin outlined triangle, `Δ` for a bold Greek delta,
     `≷` for the two stacked exchange heads, `▼` and `▸` for small solid legend markers,
     and `⬆` for an up arrow with a wider head and the regular arrow's height;
   - a scan whose printing is flawed where the card repeats itself gets `patch: X Y W H from X2 Y2 turned`
     (crop pixels at the extraction scale): the box at (X2, Y2), turned 180 degrees, is pasted over the
     box at (X, Y) before tracing. SD-12B's upside-down row takes the upright row's clean arrow pairs,
     its own gold arrows being misregistered, with white showing below them;
   - a label printed as a drawing (a circuit, a diagram) gets
     `trace: f B` (row and key) or `trace: title` (add ` thin` for thin or dim strokes), and
     `tools/card_vector.py measure COLLECTION` traces it from the scan.
     A diagram drawn larger than printed, for legibility, gets `diagram: NAME`
     instead: tools/card_diagrams.py draws it from measurements taken on the scan,
     in straight strokes and the card's font (SD-07A's triangle, twice its printed
     height), and `measure` writes its graphic line.
3. When the drawing matches the scan, delete the `status: draft` line. Leave it
   while anything printed is uncertain, with a `# unsure: ...` comment.

A side without a usable scan keeps `source: catalog`. If the same printed card is
scanned in another collection (the draft says where), transcribe it from that
scan; otherwise its catalog labels stand, and nothing is invented for the gold row.

`tools/card_vector.py glyphs` lists characters the embedded fonts cannot draw.

## Next

- User-written cards, a blank card with the user's A-E labels, are planned for
  later: the template draws any `np_card_vector`, so a blank card needs only the
  labels.

## Cards measured on 600 dpi scans

18 sides of 17 cards, whose manual pictures were not readable, were drawn and
measured against 600 dpi scans of the cards. Their `card_images` records carry
`scan` (the scan's hash, size and the card's bounds in it). The scans are not
kept in the repository, so `card_vector.py` leaves those sides' measured lines
as they are: `measure` and `check` do not re-measure them, and `gallery` and
`sheets` leave them out. What the scans showed, now in the renderer: the Finance
Pac's boxes are heavy (0.042 of the card's height for `\boxall`, 0.27 of the cap
for `\box`) and as high as two caps, boxed labels sit higher than the other
labels, and the whole Finance Pac prints its ID and title higher than the
template (`id-shift:` and `title-shift:`, measured, Finance only).
