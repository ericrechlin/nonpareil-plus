# Face design rules

Every rule about faceplates (front faces and back faceplates), one line each, with the test that enforces it. **Read this before
changing a face.** When a rule here and a photograph disagree, ask; when a face change breaks a
rule, the test named should fail (and if the rule says NO TEST, nothing will catch it: check it by
hand and say so in the commit).

"Enforced by" names CTests (`ctest -R NAME`) or harnesses. **NO TEST** means that nothing but the golden
hashes (`face-pixels-<model>`) notices a change: they say that a face looks different, not which rule it
breaks. `face-assets-<model>` compares every legend, switch label and bracket heading with the transcription.

## References and method

| Rule | Enforced by |
| --- | --- |
| When in doubt about appearance, HP's official press photographs decide (`HPPressPhotos.zip` SHA-256 `770d2d9f…eb127`); a face cites the file it measures from | process |
| Don't follow a handbook's stylised drawing where a photograph of the real calculator differs (the HP-35 was redrawn from the version 1 photo) | NO TEST |
| Legends are transcribed independently (handbook keyboard figure or press photograph) and must match string for string | `face-assets-<model>` for every adaptive face |
| No more work on bitmap faces; every model gets an adaptive face built the way the Voyagers are, and bitmap fixes go into the adaptive faces | process |
| Rotated (portrait) versions once a face's original orientation is right; a two-face skin switches by window shape | `face-pair-15c`, Windows `adaptive-rotate-15c` |
| Adaptive faces can stretch to any shape. On Windows, Linux and macOS, View > Keep Proportions is on by default. Ctrl reverses the choice during a drag. | Windows `test_windows_keep_proportions.ps1`, web `test_web_adaptive_resize_proportions.py` |

## HP logo

| Rule | Enforced by |
| --- | --- |
| One logo, the same on every model (`tools/hp_logo.py`); version 1 HP-35's is the right one | NO TEST |
| The head-on emblem has the same frame thickness on all four sides | NO TEST |
| The roundel stays round at any stretch, and the blue field's curve stays a true half circle, so no black shows through | `face-resolve-*` (`np-face-test`: uniform disc round at every size) |
| Black-and-blue logo: the "HP" in the middle stays entirely black (a black disc under the roundel) | NO TEST |
| Spice: the logo's background (frame and roundel disc) is the faceplate's own colour — silver, gold on the 38C — never white; the brand strip is broken either side of the logo box | NO TEST |
| The HP logos come from the emblems (third_party/emblems): the faces draw them as paths; the HP-65/67/97 cards print the card emblem, its fields outlined (U+E000 in the cards' font) | faces: NO TEST; cards: `card-vector-logo`; no face font carries a glyph outside Heros and the keycap symbols: `face-rule-heros` |

## Brand text (HEWLETT-PACKARD and the model number)

| Rule | Enforced by |
| --- | --- |
| Drawn head-on at its real size, not narrowed by the photographs' angle; one size per family, in millimetres | NO TEST |
| Voyagers: "H E W L E T T • P A C K A R D", larger and bolder | NO TEST |

## Fonts and glyphs

| Rule | Enforced by |
| --- | --- |
| Plain key text in a Helvetica-like face: TeX Gyre Heros (no licensing issues) | `face-rule-heros` (every text glyph of every face font against TeX Gyre Heros's own outlines, Regular, Bold and Regular grown to medium) |
| Symbols from the keycap fonts: tailless `<` `>` (sharp outside, rounded inside) on STO, RCL and the exchange keys, √ with a bar over the x, Σ, the x and y variables, the wide slash (R/S, 1/x), filled-triangle arrows, the serifed variable I | `face-rule-keycap-symbols` (no plain ≷ Σ / → ↑ ↓ ← x y ≤ √ ∫, lone `<` `>` or lone I in any adaptive face's key legends; every keycap symbol put back as its plain character is caught); the glyphs' source: `face-rule-heros`; NO TEST for "the long back-arrow U+E10B is used solely on the 15C's back-arrow key" |
| The early HP-35 has its own ENTER arrow and x≷y arrows (U+E120, U+E121); the later models use the standard ones | NO TEST |
| the symbol glyphs emboldened to match a bold primary legend | NO TEST |
| The e of eˣ is the custom glyph (the keycap fonts' geometric e, square-cut terminals, round open bowl), never a Helvetica-like letter | `face-rule-keycap-symbols` (a plain e where the face's fonts carry U+E117) |
| The HP-01's a shift legend is a single-story a, from Jost (SIL Open Font License 1.1), in its own font file, never merged into the Heros subsets; the face sets no other text in it | `face-rule-hp01-jost` (the subset rebuilt byte for byte from the SHA-checked source; its a is Jost's single-story `a.alt`, not the two-story a or Heros's; every default HP-01 face sets the a, and only the a, in it) |
## Legends: weight, size, placement

| Rule | Enforced by |
| --- | --- |
| Classics: shift legends close above their keys (the photographs' 0.0185 widths from ink to key), the 80's COMPUTE on its row's legend line, the 45's DEG at ENTER's right (0.92 of it), the 55's ± after H.MS with the − on the baseline and its CL .R with a baseline period after a small gap | `face-assets-55` (CL .R transcription); NO TEST for the distance |
| Classics: − + × ÷ centred on their keys (their ink, not their capitals' line) | NO TEST |
| Classics: superscripts at the photographs' proportions: xʸ's y and ¹/x's 1 as tall as the x, yˣ's x about half the y | NO TEST |
| Model number matches the wordmark's type size when both share an adaptive bottom nameplate. A light label caps the number at 0.85 of the label height. | NO TEST |
| The model number's characters set apart as HP printed them on the standard portrait nameplates: a thin space (half a space) in the 21, 22, 25, 27, 35, 45, 55, 65, 67, 70 and 80, a full space in the 91, 92, 95C and 97; the 25C, 29C and 19C closed up, and every landscape face's number as it was | NO TEST |
| The 19C's HP logo no taller than its white label | NO TEST |
| The 29C's white nameplate line taller than the HP logo, slightly (1.05 of it; the photograph's label is the shorter) | NO TEST |
| Voyagers: primary legends bold, gold and blue shifted legends in one medium weight | NO TEST |
| Classics: the 45, 55 and 80's gold √x at 2/3 of the size measured first (it drew too big) | NO TEST |
| Legends larger than the first faces (sized from the press photographs); Voyager primaries between the old and the larger size, shifted ones as they are; a primary √x 1.15 times larger | NO TEST |
| Woodstocks: the 1 of 1/x a full digit, taller than the x and raised (19 against 15 px on HP 21.jpg), not the figures' small unraised 1 (the 29C's and 19C's R/S fronts drawn raised against their handbooks) | `face-assets-<woodstock>` (transcription); NO TEST for the size |
| Classics: the 55's blue -1 at 1.3 and its unit-conversion arrows at 1.0 of the legend; the 70's ENTER a space before the arrow and its CLX's X the x glyph at the CL's height; the 80's CLx grown to the CL's height and its gold Σ− centred on the Σ | `face-assets-55/70/80` (transcription); NO TEST for the sizes |
| 16C: the `<` and `>` on STO and RCL larger still (0.79 of the blue capitals) | NO TEST |
| Super- and subscripts made larger, to be readable | NO TEST |
| A legend's pieces are one unit: a base and its superscript (SIN⁻¹, yˣ, 10ˣ), 1/x, Σ+, two-line legends and arrow pairs keep their design spacing and their centre or alignment on the key at every stretch | `face-legend-units` (`np-face-test legend-units`: every shipped adaptive face at 2:1 and 1:2, design-unit offsets within 1e-9; planted: a script piece without its uniform anchor) |
| Selected key legends draw the variable x at cap height. On the 91, 92, 95C and 97, CL x goes halfway to cap height and LAST x keeps its lowercase height. | NO TEST (golden lock: `face-pixels-<model>`) |
| x̄: the bar the full width of the x | NO TEST |
| Voyagers: every bevelled key's primary legend (f and g too, the 12C's ÷ × − + STO RCL, every 10C key) on the line above the front face; ON, without a bevel, stays centred | NO TEST |
| ENTER's text and a primary 1/x centred on the key's top surface | NO TEST |
| 1/x as on the calculator: the 1 higher, the slash taller and closer to the x | NO TEST |
| A final + − × ÷ centred on what precedes it: Σ+, Σ−, DBL÷, DBL×, 12×, 12÷ | NO TEST |
| 15C integral: x directly above y; larger than the gold capitals; its baseline no higher than ISG's beside it | `face-assets-15c` (transcription); NO TEST for layout and size |
| 16C: 1’S and 2’S with a typographic apostrophe; "L J" spaced | `face-assets-16c` (transcription) |
| 12C: "x w", "x̂ , r", "ŷ , r" spaced | `face-assets-12c` (transcription) |
| Bracket headings (CLEAR, SHOW, SET COMPL, BOND, DEPRECIATION) bold, centred over the keys they span; SHOW close to its keys like the other gold labels | `face-assets-<voyager>` (the headings' text); NO TEST for weight and place |
| Bracket lines extended closer to their text (15C, 16C) | NO TEST |
| The keyboard frame never overlaps the gold top-row legends; gold legends in a row keep apart | NO TEST |
| Legends contrast with what they are printed on (at least 4.5:1) | NO TEST |

## Case and family identity

| Rule | Enforced by |
| --- | --- |
| Classics head-on: the case ends at the front face's bottom (the press photographs' bottom wall, seen from above, left out), so only a thin band shows below the nameplate's foot line; the bottom tapers like the top (the photographs' silhouette rounding); the plate's silver rim runs down past the brand strip into the foot line | NO TEST |
| Classics: a thin dark border round each key (the photographs' 0.0023 widths) | NO TEST |
| The red-dot 35's ENTER row and above carry that same thin ring (not the photograph's 9 px well as a thick outline); their click rectangles keep the photographed well extent | NO TEST |
| Non-Voyager cases curve at top and bottom as in the press photographs (not rectangles) | NO TEST |
| Woodstocks (21, 22, 25, 25C, 27, 29C): one case, identical size and shape; only legends, faceplate printing, upper key colours (dark olive on the 27) and shift keys differ; the 27 has one switch; tapered top and bottom with the light case side showing | `faces-woodstock-family` (the same key boxes); NO TEST for the rest |
| Spice: the faceplate is not square — its sides curve in, a little at the top and more at the bottom (HP 34C.jpg's border), and the case sides curve in beside it, thin (the photographs' visible band, the plate-to-case groove not counted) | NO TEST |
| Spice (31E–38E): one case, size, shape and colour; only legends, printing, upper key colours (medium grey on the 34C) and shift keys differ; the 31E/32E one switch, the others two of the same size and place | `faces-woodstock-family` (the same key boxes); NO TEST for the rest |
| HP-65: the Classic case with the 55's key sizes and coloured sides, taller for the card; the chrome ring above the display; faint card slots on both sides; Woodstock key shapes; − + × ÷ narrower than the other keys (the 67 the same) | `face-assets-65`, `face-assets-67` (transcription); NO TEST for the case |
| HP-19C: a Woodstock with the 65's chrome ring and the traced "Continuous Memory" script; the same script on the 25C and 29C, not on the 25 | NO TEST |
| HP-19C: the silver ring is the faceplate's, round the display and the keyboard only: a straight top edge just above the display (on the keyboard panel's top edge), none of the ring beside the printer (HP 19C.jpg: the edge 21 photograph px above the display's window, y 603 against 624) | NO TEST |
| HP-35 version 1 and version 4 differ only in the "35" (with HEWLETT-PACKARD respaced), the keys of the ENTER row and above, and the red dot; otherwise the same, in the red-dot model's colours | `face-assets-35` (transcription); NO TEST for the rest |
| HP-35 colours halfway between the two photographs' wherever they disagree: the plate, and the blue keys (their front deepened, hue kept, so white legends reach 4.5:1); both HP-35s equal; the other Classics keep their own photographs' plate | NO TEST |
| HP-35: the lines right of HEWLETT-PACKARD on the bottom bezel line up | NO TEST |
| HP-41C, 41CV, 41CX: √x at the photograph's size; the + of Σ+ and the − of the gold Σ− centred on the Σ, sized as printed | `face-rule-hp41-legends` (measured on the faces painted at the photograph's scale against HP 41C.jpg) |
| HP-41C, 41CV, 41CX: one case and colours, the band round the keys silver on the C and gold on the CV and CX; the case and the keyboard faceplate tapered at the top and the bottom, the keys a rectangular grid; the overlay tab reaching the faceplate's edge | `face-rule-hp41-case` (measured on the painted faces against HP 41C.jpg) |
| Voyager emblem shaped like the real one: a square black badge, two light panels, the roundel above the extended model number | NO TEST |

## Switches

| Rule | Enforced by |
| --- | --- |
| Every OFF/ON switch works, also where the bitmap faceplate had none (HP-35, 45, 55, 65, 67, 80, 21, 22, 27, 29C, …) | `face-switch-<model>-<n>` (`np-face-test switch`), Windows `face-switch`, web `test_web_adaptive_faces.py`, Android `PowerSwitchTest` |
| An OFF/ON switch moves only by a slide; a click or tap on either side does nothing; other switches still step on a click | `face-switch-<model>-<n>`, `power-switch` (Windows), `test_web_power_switch.py`, `PowerSwitchTest` |
| HP-35 version 1: the red dot red only while ON; OFF, a circle a little darker than the plate | NO TEST |

## Display

| Rule | Enforced by |
| --- | --- |
| Voyager LCD surround a slightly darker faceplate colour (silver; gold on the 12C), not black | NO TEST |
| Voyager annunciators on one baseline, the same size, readable at small sizes, close to the digits | `face-resolve-<model>` (`np-face-test`: one baseline and size, a minimum pixel size) |
| Voyager glass and digits to the press photographs' proportions (glass 0.52–0.58 of the faceplate, digits 0.93–0.98 of their pitch) | NO TEST |
| HP-01: a legible, smoothly drawn display (no blocky segments, round dots) | `face-rule-hp01-display` (point and colon round dots, the colon's two apart, as large as a bar is thick; bars slanted, tapered, one piece each and apart); `segment-coverage`, `display-coverage-*` (smoothed coverage) |
| HP-01: LED digits shaped like the real watch's: 0.61 of their height wide, slanted 0.15, thin even strokes (0.075, bars 0.08) with sharp corners, 1.40 heights from cell to cell; one geometry (`tools/hp01_led.py`) for both skins | `face-rule-hp01-display` (each skin's digit measured against the photograph within 0.02–0.04) |
| HP-01: the display's two dot signals are the colon's two dots: a point is the colon's lower dot (no separate low point), a colon exactly two dots (never three); both skins (HP-01 Owner's Guide p. 12) | core: `cricket-watch-keys` (a colon cell lights bits 14 and 16 only, a PM point bit 14 alone); skins: `face-rule-hp01-display` (adaptive face and stock chart: one round dot each, the point below the upper dot and within the digits, no dot on a bar) |
| HP-01: keyboard plate and display crystal near black (the real watch); crystal and plate meet in square corners, only the watch's outer corners round; both skins | `face-rule-hp01-plate` (measured on the stock background and the painted face) |

## Back faceplates

| Rule | Enforced by |
| --- | --- |
| Backs are drawn art, not scans or photographs; the 41C/CV/CX drawings are right | `back-diagram`, `back-art-generated` |
| The 16C's shift and rotate diagrams and C/G table agree with the Owner's Handbook and the ROM | `hp16c-back-label` |
| No credit or source line on any back | `back-diagram` |
| A Voyager back reflows for a portrait window: its grouped regions (tables and boxed notes, split at the label's own whitespace) stacked in reading order, each unresized and centred; the same ink, moved whole | `back-diagram` (portrait labels present, taller than wide, orient maps them; the art in `back-art-generated`) |
