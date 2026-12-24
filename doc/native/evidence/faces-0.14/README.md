# HP-10 and HP-65 faceplates

## What changed

Both models now have a faceplate drawn from HP's own documents. The keyboard
layout, key shapes and every printed legend follow the keyboard figure in the
model's Owner's Handbook. The colours come from HP's colour photographs, and
the size from HP's published dimensions at 40 px per cm (the HP-65 at 42, see
"Choices and deviations"). It is drawn art, not a photograph.

- **HP-10:** the real keyboard, with five small function keys over the
  adding-machine keypad (wide 0, tall + =). It has cream digit keys, blue
  S/T/−/+= keys and the blank gold shift key. The printer window and the
  paper-advance thumbwheel are above the display, and the printed paper
  appears in the window. The OFF/ON and DISPLAY/ALL/PRINT switches are real
  slide switches.
- **HP-65:** the sculpted keys with their blue legends on the front face, the
  gold and blue shift keys, and the gold legends and CLEAR bracket. The black
  card window above A–E shows the power-on functions 1/x, √x, yˣ, R↓ and x≷y.
  When a card is loaded, the card's labels are drawn in that window. The
  W/PRGM–RUN switch slides, and the OFF/ON switch is printed in ON.

The before/after renders below are the production renderer after 2 ENTER 3 +:
5.00 on both, and the HP-10's tape shows "2.00 +" and "3.00 +".

| | |
|---|---|
| HP-10 before/after | HP-65 before/after |
| HP-10 figure vs face | HP-65 figure vs face |

The landscape layouts are reflowed from the new faces as before:
HP-10, HP-65.

## Sources

All of these are HP publications, read from the scans listed. The scans are
not bundled.

| What | Source | File (SHA-256) |
|---|---|---|
| HP-10 keyboard, legends, proportions | *HP-10 Owner's Handbook*, 00010-90001, February 1977, "HP-10 Keyboard Index", printed page 6 (PDF page 8) | `hp10-oh-en.pdf`, literature.hpcalc.org/community (`fd832e0fc2ca654bd4e52d7ab846194c2985cf21690c2ac7ad2715f5582df1cf`) |
| HP-10 colours; dimensions 16.5 × 8.8 × 4.0 cm, 342 g | *HP Personal Calculator Digest*, Volume 3 (1977), page 15 (photograph and "Physical Specifications") | `hpdigest-vol3.pdf`, literature.hpcalc.org/community (`671e194ac892b3c19084a156b68400391afcab160862cb5fbfdca2737d6ab728`) |
| HP-65 keyboard, legends, proportions | *HP-65 Owner's Handbook*, 00065-90200, January 1974, keyboard picture, printed page 6 (PDF page 8). Relational-test symbols: Figure 4-5, page 63 | `hp65-oh-en.pdf`, literature.hpcalc.org/community (`812d5edd68b9ffafa4b3a6e976b4b4034d916e0c3f05c7683feed5224be43a49`) |
| HP-65 colours; dimensions 14.7 × 8.1 × 1.8–3.4 cm, 312 g | *Hewlett-Packard Journal*, May 1974: cover photograph; C. C. Tung, page 2; Specifications, page 7 | `HPJ-1974-05.pdf`, worldradiohistory.com HP-Journal archive (`87a84d24ca68f3009d543b8d80bf846131d94b5d94d36fc4cf478081682fa5ce`) |

The legends were also transcribed independently from the two figures, from the
scans alone and without looking at any skin
(`tests/hp10-keyboard-legends.tsv`, `tests/hp65-keyboard-legends.tsv`). The
faces match them string for string. The two readings agreed on every key; the
transcriber's notes are kept in the files.

## Measurements

Figure coordinates are pixels of the handbook's 400 dpi page image.

| | HP-10 | HP-65 |
|---|---|---|
| Case in the figure | x 540–1425, y 655–2340 | x 362–937, y 522–1650 |
| Published width × length | 8.8 × 16.5 cm (ratio 0.533) | 8.1 × 14.7 cm (ratio 0.551) |
| Figure width × length ratio | 0.525 (within 2 % of HP's figures) | 0.510 (the figure is 8 % longer) |
| Scale | 8.8 cm → 352 px (40 px/cm) | 8.1 cm → 340 px (42 px/cm) |
| Face | 352 × 670 | 340 × 667 |
| Keys | top rows 43 × 25 on a 65.6 px pitch; keypad 52 × 25 on 83.5; + = 52 × 72 | 41 × 30 on a 54 px pitch; digit keys 43 wide on a 78 px pitch |

The HP-65 figure and the cover photograph agree with each other, and both are
about 8 % longer, relative to their width, than HP's published 14.7 cm. The
face keeps the figure's layout and takes its scale from the published width.

## Choices and deviations

- **GTO's front legend is x≤y.** The 0.13 skin had x≥y. Both the keyboard
  picture and Figure 4-5 print x≤y.
- **CLx and LST x.** The figure draws the italic x at capital height. The HP
  Journal text writes CLx and LSTx, so the lower-case x is kept.
- **The HP-10 print switch reads DISPLAY / ALL / PRINT,** as in the handbook
  figure and text. The Digest photograph shows an abbreviated DSP / PRT.
- **HP-65 card window.** All frontends derive the card band from the A–E keys
  (`np_card_geometry_make`): band 33,156,270,51, title strip and five label
  cells. The window is drawn from the switch strip down to the band's lower
  edge, so the band lies inside it
  (outline: band green, title blue, cells magenta). The
  figure's window ends about 10 px higher above the keys.
- **The HP-65 is drawn at 42 px/cm, not 40.** At 40 its A–E pitch (51 px)
  gave the card band a 10 px title strip, 7.5 px at 75 % display scale,
  under the 8 px that Android's card band needs
  (`tests/android/CardBandTest`, failed on the Android emulator). At 42 the pitch is
  54 and the strip 11 px (8 px at 75 %). The face is otherwise the same
  drawing, 5 % larger.
- **Legend colours** were darkened slightly where the photograph's tones fell
  below a 4.5:1 contrast (WCAG AA). This affects the HP-65's blue front
  legends and the HP-10's blue keys under white legends.
- **The HP-10 paper** is 168 px wide, one pixel per printer dot, centred in the
  printer window.
- **LED digits** use the shared Classic/Woodstock segment chart, as before.
  The face carries the same segments as polygons.
