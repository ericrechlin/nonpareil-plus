# tools/face-svg: SVG import and export for `.face` files

Turn a nonpareil `.face` file (the adaptive vector faceplate format,
`doc/native/adaptive-skins-poc.md`) into an SVG you can open and edit in
Inkscape, and turn the edited SVG back into a `.face`.

    cd tools/face-svg
    python3 -m nonpareil_face_svg face2svg 15c.face          # 15c.svg + 15c.npface.json
    python3 -m nonpareil_face_svg svg2face 15c.svg           # reads 15c.npface.json, writes 15c.face
    python3 -m nonpareil_face_svg preview 15c.face --size 900x350   # the face as a window that shape shows it

Python 3.9 or later, standard library only. GPL-2.0-or-later, as the rest of the face tools.
It began as its own repository (`nonpareil-face-svg`); its history is kept here.

The app's own faces are in `pacs/adaptive/faces/`; the `.face` file is the source of a face,
so a face changed here replaces that file.

## What you get

- `NAME.svg`: one `<svg>` whose `viewBox` is the face's design canvas, so a
  `.face` coordinate is an SVG coordinate. Document order is drawing order.
  Text is live `<text>`, set in the face's own fonts (`@font-face` rules point
  at the TTFs beside the SVG).
- `NAME.npface.json`: what SVG cannot hold: the header statements (`size`,
  `aspect`, `font`, `color`, `background`, `overlay-scale`), the colour table, the cap height
  used to turn the format's cap-centre `text` Y into an SVG baseline, key codes
  by element id, switch positions and defaults, leading comments.

## How an element maps

| `.face` | SVG |
| --- | --- |
| `rect`, `ellipse` | `<rect>`, `<ellipse>`. The renderer draws a stroke *inside* the box, so the SVG shape is inset by half the stroke width |
| `gradient C1 C2` | a two-stop vertical `linearGradient` named `g-C1-C2` |
| `line` | `<line stroke-linecap="round">` (the renderer's lines have round ends) |
| `path`, `path+` | one `<path>` (`M L Q C`; `H V` and relative commands are read on import) |
| `text` | `<text>`; `y` is baseline = Y + cap height x size / 2 |
| `uniform AX AY` | `data-np-uniform="AX AY"` (no visible effect at design size) |
| `key` | transparent `<rect class="np-key" id="key-35">` (negative codes: `key-m14`) |
| `display`, `digits`, `paper` | `<rect class="np-display">` (fill = glass colour), `np-digits`, `np-paper` |
| `segment`, `annunciator` | `<g class="np-seg">` (hidden polygon), `<g class="np-ann">` |
| `switch` | `<g class="np-switch" id="switch-N">` with `np-box` and optional `np-area` rects |
| `tag` | an empty `<g class="np-tag" data-np-tag="frame">` marking the items that follow (keyboard overlays); no drawing |
| `when N P shape` | the shape itself, with `data-np-when="N P"`; positions other than the default carry `display="none"` |
| `when key CODE STATE item` | the item itself, with `data-np-when-key="CODE STATE"`; the pressed state (1) carries `display="none"` |
| `gradient C1 C2 horizontal` | a left to right `linearGradient` (`g-C1-C2-h`) |
| `texture`, `yscale`, weights | `data-np-texture`, `data-np-yscale`, `data-np-weight` (no visible effect in the editor; `book` and `medium` text is live) |
| point anchors | `data-np-path-anchors` ("first count X Y" per run of path commands), `data-np-anchors` on a line |
| `matrix`, `sign`, `printhead`, `compact*`, `stretch-anchor`, `stretch-controls` | an empty `<g class="np-mark" data-np-mark="...">` in its place among the others; no drawing |

A file with no `size` statement (a part that another face includes) gets a canvas
around its own coordinates, and grey stand-ins for colors it does not define.
The stand-ins are not written back.

`when` shapes stay flat, in file order, rather than nested in their switch's
group: statement order is drawing order, and nesting would reorder it.

## Round trip

Comments, blank lines and spacing are kept. Each element also carries `data-np`, the statement exactly as written. On
import the cache is used while the element's own attributes still agree with
it (so an untouched face comes back byte for byte); once an element is edited
its attributes win and the statement is rebuilt from them. Tests:
`cd tools/face-svg && python3 -m unittest test_roundtrip test_stretch` (from
`tests/`; CTest runs it as `face-svg`). They run on every face under `nui/` and `pacs/`
(a few of them in an ordinary build, all of them at release); `NP_FACE_TEST=/path/to/np-face-test` also checks each
rebuilt face with the app's own loader. `FACE_SVG_EXTRA=DIR:DIR` adds every face
under those folders, for other emulators that use this renderer.

## What import accepts

`rect`, `circle`, `ellipse`, `line`, `path` (`M L H V Q C Z`, absolute or
relative), `text`, `g`; paints as `#rrggbb` (with `fill-opacity`) or this
tool's two-stop gradients. A colour with no name in the table is written as
`#RRGGBB` where it is used. It refuses, naming the element: `transform` (in Inkscape,
Preferences > Behavior > Transforms > Store transformation: Optimized, then
re-save), arcs and smooth curves (`A S T`), `image`, `clipPath`, `filter`,
other gradients.

Cubic `C` is the `.face` cubic path command; apps older than 0.19 refuse a face that uses it.

## Editors

Target: Inkscape (it keeps the `data-np*` attributes and ids). Figma and some
other tools drop `data-` attributes and rename ids. Then the metadata file is
the only thing carrying key codes (by id), switch positions and defaults, and
colour names; `uniform` anchors and `when` states are lost, so draw those in
Inkscape.

## Stretch preview

`preview FILE.face --size WxH` (or an SVG with its metadata) applies the
format's stretch rules (native/face.c `np_face_resolve` and the item mapping)
and writes an SVG at that size: per-axis stretch within the face's `aspect`
limits, letterbox beyond them, boxes with each edge rounded, `uniform` items
scaled by `s` about their anchor, text size by `s`, `stretch-anchor` groups and
point anchors, the digit block and segments with the rounded-down cell,
annunciators by the grow rule. `compact` statements are not applied. The
result is a plain face, so `face2svg`-style SVG of it is what you see.

## Tests

From `tools/face-svg/tests`: `python3 -m unittest test_roundtrip test_stretch` (fast, no
extra packages; the CTest `face-svg`). `test_render.py` is opt-in, not in CTest. Set:

- `NONPAREIL_REPO` (default: this repository): where the shipped faces and
  prepared calculators are.
- `NP_FACE_TEST=/path/to/np-face-test`: every rebuilt face goes through the
  app's loader; with numpy, Pillow, Playwright (Chromium) and the prepared calculators (`build/runtime/faceplates`), `tests/test_render.py` draws
  the SVG and the app's renderer (`np-face-test render-one`) and compares them.
  `RENDER_SAMPLE=15c,35,...` picks the faces (default ten; all 65 take three minutes).

The pixel test, for each face at its design size and at three stretched sizes:
both frames are averaged over 8 x 8 pixels (text anti-aliasing differs between
Skia and the app's stb_truetype rasterizer, a box in the wrong place does not
hide), leaving out the LED glass and the annunciators (the SVG always shows
their labels, the app only the lit ones). On all 65 faces at four sizes the
worst frame has a mean difference of 2.7 of 255 and no block over 40; the
test fails at 3 and at 0.5 % of blocks.
