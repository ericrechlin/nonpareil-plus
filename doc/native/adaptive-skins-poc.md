# Adaptive (vector) faces: technical description

This page documents what is built. The bitmap skins, KML and every current
behaviour are unchanged and remain the default. An adaptive face is an
opt-in, separate skin entry.

| Milestone | Status |
| --- | --- |
| 1. Face format, resolver, host tests | **done** |
| 2. Anti-aliased rasterizer, font subset, pixel-hash tests | **done** |
| 3. Win32 live resize | **done** |
| 4. Web | **done** |
| 5. Android | **done** |

## How a face is opened

A KML names a face in its global block; everything else in that KML is
scancodes:

```
global
	model "15c"
	face "15c.face"
end
scancode "Return" map 0 36 end
...
```

`np_open` parses the KML as usual. If it names a face, `np_face_open`
(`native/face.c`) loads the description, resolves it at its design size and
fills the `kml_t`:
- buttons with explicit offset and size;
- display offset, size and colours;
- digit count, cell size and offset;
- segment colours;
- annunciator rectangles.

It also builds the face pixels, the annunciator layer and the segment chart.
Everything after that is the existing code: `np_render`, the
segment-coverage cache, pointer input, rollover, state files and paper all
see an ordinary skin. A face KML must not also declare images, buttons, a
display or paper, and a face skin is refused in legacy `NP_RAW_IMAGES` builds.

`np_set_render_size(app, w, h)` re-resolves the face for a new canvas.
Calculator state, held keys and peripherals are untouched. New buffers are
built first and swapped in only on success, so a failure leaves the previous
size in place. Bitmap skins return false and are unchanged.
`np_is_adaptive(app)` tells a frontend which kind it has.

### Two faces: landscape and portrait

A KML may name a second face, the other orientation of the same calculator:

```
	face "15c.face"
	face "15c-portrait.face"
```

The first is the face the skin opens with, at its design size. The two must
agree on everything the core sees by number: key codes, annunciator indices,
segment bits and digit count. `np_open` and `np_skin_preflight` refuse a pair
that does not (`np_face_compatible`), and a third `face` line is a KML error.

`np_set_render_size` then chooses a face by the window's shape
(`np_face_pick`), with no aspect value built in:

1. A face's range of window aspects (W/H) is its design aspect times its
   `aspect` limits.
2. A face whose range holds the window wins over one that would letterbox.
   If both would letterbox, the smaller letterbox wins.
3. If both hold the window, the face whose design aspect is nearer the
   window's (as a ratio) wins.
4. A tie keeps the current face.

For the 15C (558x350 and 427x810, both with limits 0.45 to 2.2), the switch is
at W/H = sqrt(1.594 x 0.527) = 0.917. The window's shape alone decides, so the
result does not depend on which face was showing. The face not shown is kept
for the next resize. Buttons keep their `kml_t` records, matched by key code,
so a key held through a rotation stays held.

`tools/prepare_models.py` stages a template that names two faces twice:
- `<m>-adaptive/`, landscape first;
- `<m>-portrait-adaptive/`, the same KML with the faces swapped, titled
  "... Portrait Adaptive (experimental)".

Both carry both faces, and either one rotates. On the frontends:
- **Win32:** View > Rotate Orientation gives the window the other face's shape
  at the current scale, in place, with no skin reload. Choose Calculator lists
  the portrait twin right after the adaptive entry.
- **Android:** the adaptive skins rotate freely, and the view's size picks the
  face.

Tests: `np-face-test pair` (CTest `face-pair-15c`) and
`tools/test_windows_adaptive_rotate.ps1`.

## Stretch rules

For a target `W × H` and a design canvas `W0 × H0`:
- `sx = W/W0` and `sy = H/H0`, limited to the face's `aspect MIN MAX` range
  of `sx/sy`. Beyond it the face letterboxes in its `background` colour
  instead of distorting.
- `s = min(sx, sy)`.

| Element | Mapping |
| --- | --- |
| `rect`, `ellipse`, `line`, `key`, `display` | Corners map per axis, so keys, gaps and panels stretch, and adjacent boxes stay adjacent after rounding |
| Corner radius, stroke and line width | × `s` |
| `text` | A plain anchor maps per axis (a one-piece legend stays centred on its key). The pieces of a multi-piece legend share one `uniform AX AY` anchor, which maps per axis; each piece is placed at `s` about it, so the legend stays centred or aligned on its key and its pieces keep their design spacing. Glyph size is × `s`, so text never distorts |
| LCD digit cells | × `s`, rounded down so the block never outgrows the glass, and centred where the design block's centre maps |
| Segments | Polygons in design cell units: drawn into an exact-colour chart at 4× the resolved cell, which `segment_coverage.c` area-averages into 16-level coverage |
| Annunciators | Position and size × `s` relative to the digit block, so they stay under their digits |

## Face description format (`*.face`, version 1)

UTF-8 text, one statement per line. A `#` followed by a blank starts a
comment, and `#RRGGBB[AA]` is a colour. Strings are double-quoted, without
escapes. Numbers are decimal design units. The file is at most 1 MiB with at
most 4096 drawing items. Fonts must be plain file names beside the face.

```
face 1                               # first statement
size W H                             # design canvas
aspect MIN MAX                       # allowed sx/sy, MIN <= 1 <= MAX (default 1 1)
font regular|bold|medium|book "file.ttf"   # a missing weight uses regular
color NAME #RRGGBB[AA]
background COLOUR                    # canvas and letterbox fill
rect X Y W H [radius R] [fill C | gradient C1 C2] [stroke C WIDTH] [uniform AX AY]
ellipse X Y W H [fill C | gradient C1 C2] [stroke C WIDTH] [uniform AX AY]
line X1 Y1 X2 Y2 WIDTH COLOR [uniform AX AY | anchors AX1 AY1 AX2 AY2]
path COLOR [uniform AX AY | anchor AX AY] M X Y L X Y Q CX CY X Y C C1X C1Y C2X C2Y X Y ...
path+ [anchor AX AY] M X Y L X Y ...                        # continues a filled outline (nonzero, up to 64 tokens per line)
text X Y SIZE COLOUR left|center|right [bold|medium|book] [yscale F] [angle DEG] [uniform AX AY] "TEXT"   # Y = cap-height centre
key CODE X Y W H [cover X Y W H [travel [DX] DY]]   # hit rectangle and optional press repaint rectangle
display X Y W H BG FG [TOP BOTTOM [LEFT RIGHT]]  # optional Magnify Display bounds on faces without annunciators
paper X Y W H [after-print]          # printer paper, resolved like a key; once
paperbutton X Y W H | key CODE       # Topcat paper advance, once. The declared key supplies hit and pressed artwork.
digits COUNT X Y CELLW CELLH         # digit block origin and cell
segment LETTER X Y X Y X Y ...       # polygon in cell units, 3-16 points
sign LETTER                          # the leftmost cell draws its g as segment LETTER (the Voyagers' minus), once
annunciator N X Y W H SIZE [bold|medium|book] "TEXT"    # N = KML annunciator/digit index
switch N X Y W H POSITIONS DEFAULT [area X Y W H]   # slide switch N (0-3): box, 2-4 positions
when N P rect|ellipse|line ...       # drawn only while switch N is at position P
when key CODE STATE rect|ellipse|line|text|path ...   # STATE: 0 for released, 1 for pressed
cap CODE[,CODE...] rect|ellipse|line|text|path ...    # part of these keys' caps (1-4): moves when one is pressed
```

`angle DEG` turns a text `DEG` degrees about its point (X, Y), clockwise as
seen, from -360 to 360. The glyphs' outlines are turned before they are filled,
so a turned legend is as sharp as a level one. Kerning, alignment and `yscale`
apply along the turned line. To turn a run of several texts (a superscript
beside its letter) as one, give them the same angle and turn each one's point
about the run's centre. An angle stays as written when the face is stretched.

A `cap` item is one drawing of part of a key: it is painted where it is written,
and while one of its keys is pressed, moved by that key's `travel`. It takes the
place of a pair of `when key CODE 0` and `when key CODE 1` items with the same
numbers. Declare the keys and their `cover`s first; each cover must hold the
item both where it rests and where that key moves it. An item named for several
keys, such as a four-way key with a different `travel` for each direction, moves
the way of the one pressed. What the item leaves uncovered shows whatever is
drawn before it.

A connector can follow different neighbors at its two endpoints. With
`line … anchors AX1 AY1 AX2 AY2`, move each anchor with the case, then
scale its endpoint's offset from it by the smaller axis scale. Stroke
width still uses that smaller scale. A dash in any anchor coordinate
keeps that endpoint on the ordinary transform for that axis.

For a filled trim path, `anchor AX AY` applies to every point in the
commands on that source line, including Bézier control points. Start a
new `path+` line to change the anchor or to resume ordinary case scaling.
The path remains a single filled outline and keeps its texture. For example,
a line from an anchored point to an ordinary point stretches as the anchor
and the case move apart. Put the clause after any texture options.

Point anchors apply to unconditional artwork outside a `stretch-anchor`
group. They use the existing geometry transform at the design aspect.

A `stretch-anchor AX AY` group keeps the smaller axis scale about its
anchor, which follows the case, so on a face stretched out of proportion the
group keeps its shape. The default faces (since 0.94) keep such groups only for parts
that must keep their shape (the switches, the printhead). Its keys map per
axis with the face, as the original Adaptive faces do, so a key as tall as
two rows still spans them. Each legend keeps its proportions with
`uniform AX AY` about its own center.

Declare the key and its `cover` before its `when key` artwork. The cover must
contain the released artwork and the pressed artwork after travel. The renderer
rounds the cover outward and adds one device pixel on each side.

`travel DX DY` offsets the pressed artwork in design units, with positive values
moving right and down. Each component scales along its own axis. For example,
`travel -3 0` moves the artwork three units left. `travel DY` has the same
meaning as `travel 0 DY`. Omitting the clause defaults to `travel 0 -5`.
The hit rectangle and key code apply in both states.

For wider magnified glass, mark its decorative frame rectangles with `tag display-frame`
and reset the tag after the last rectangle. While Magnify Display is on, the
renderer scales these rectangles with the glass.

Magnify Display grows the digits' ink as far as the glass (less a small
margin) and any annunciators allow, keeping the glyph's shape; the gap
between digits may close to 0.45 of a glyph's width. The row is never
narrower and the digits never smaller than in the plain layout. Where the
width limits first, the digits may also grow up to 1.75 times taller. A
`display` line inside a `stretch-anchor` group has its magnify bounds mapped
with the group, so the magnified glass keeps its shape when the face is
stretched.

`uniform AX AY` keeps a shape's proportions when the face is stretched: it
scales by `s` about the anchor (AX, AY), and the anchor maps like any point,
as text scales about its own anchor. The HP logo (`tools/hp_logo.py`) draws
its frame, halves and disc this way about its centre, so at any stretch the
blue field's curve stays the half circle round the roundel and no black shows
. On `text` it places the anchor at `s` about (AX, AY):
the pieces of one legend (a word and its superscript, ¹/x, two shift
legends side by side) share one (AX, AY) and keep their spacing at any
stretch, where plain anchors, mapped per axis, spread apart. Every
multi-piece legend in the shipped faces uses this:
`np-face-test legend-units` checks every shipped adaptive face at 2:1
and 1:2, including a planted plain script piece. On `line` it
keeps the line's slope and length in proportion.

`path` takes `M` (move), `L` (line), `Q` (quadratic: one control point) and, since 0.19, `C` (cubic: two control points, then the end point; the same curve as an SVG `C`). stb_truetype's rasterizer flattens all curves, so a face with no `C` draws exactly as before and every existing face is unchanged. `path` fills closed outlines (each M starts a contour; contours close
themselves; nonzero winding, so holes wind the other way), with
stb_truetype's rasterizer and exact-area coverage. It carries traced
lettering: the "Continuous Memory" script, filled with its
photographed stroke weight, `uniform` so it keeps its shape.

Drawing is in file order. Errors name the file, the line and the problem.
`np-face-test resolve` covers the general malformed cases, and
`np-face-test switch` sixteen malformed switch statements.

**Switches**. A `switch` box is both the switch's
hit area and the region repainted when it moves. It maps like a `key`, and
it must lie inside the face. Position 0 is the left (or top) end, and the
slide runs along the box's longer side. A power switch's OFF is position 0,
as on the stock skins. `DEFAULT` is the position a freshly opened calculator
takes. A face skin's KML declares no switch blocks, as it declares no images
or buttons.

`when N P` takes one `rect`, `ellipse` or `line` (the knob), which must lie
inside switch N's box; text cannot take it. The optional `area` is a larger
region repainted per position, holding the box: what a switch's position
changes nearby goes there (the version 1 HP-35's red dot, lit only while ON), while the hit box, and so the slide, stays the switch's
own. Unconditional items in the box
(the slot) are drawn in every position.

The base image is painted with every switch at its default. Each position's
image is the box region repainted on its own canvas, with that switch there
and the others at their defaults. It is byte for byte that region of a whole
paint (`np-face-test switch`). The images go into `switch_images`, which
`np_render` draws as on bitmap skins. `kml_t` gets `kswitch[N]`, with the
resolved box, the default and one record per position. A power switch
therefore moves only by a slide, and any other switch moves by a click
(native/app.c). The two faces of a pair must declare the same switches
(`np_face_compatible`).

### Inserted card contour

Faces with a handheld card reader can define the visible opening with a
transparent polygon. Keep the inscribed rectangle filled with the `window`
color so the host can still fit the card and its A–E labels.

```text
color card_clip #291f2400
path card_clip M 94 301 L 90 411 L 722 411 L 718 301
```

Choose a fully transparent color distinct from other face fills. Use one
simple contour of 3–32 vertices within the face, starting with `M` and
continuing with `L` commands. Sample curved sides with several line segments.
The face's resize transform applies to the outline. On Windows it clips the
live card art and text and limits clicks that toggle the card's display.
Faces without a contour use the usual rectangular window or bitmap holder.

### Moving printhead

Keep the normal `paper X Y W H [after-print]` statement. Its bottom is
the exit from the printer window. Place the installed paper artwork in the
background. A face can then declare one moving assembly:

```
printhead AX AY X Y W H TRAVEL INK_BOTTOM
stretch-anchor AX AY
rect ...
stretch-anchor none
printhead end
```

`AX AY` is the head's left-stop anchor. The head artwork consists of static
rectangles and ellipses with this shared stretch anchor. `X Y W H` is its
redraw cover at the left stop, with at least one design unit of margin around
the artwork. `TRAVEL` is the distance to the right stop. Both stops lie
within the width of the paper. The head rests at the right stop and prints as
it traverses to the left stop. `INK_BOTTOM` is the bottom of the row of dots
laid down by the head, below the exit. The head and vertical dot pitch use
the smaller axis scale. The head's anchor and horizontal travel follow the
face, and the print columns span the two stops.

Put fixed artwork behind the carriage before `printhead`, and put glazing and
other artwork in front of it after `printhead end`. Keep the swept cover and
the path of the paper clear of the display and control repaint areas. The
host redraws that region while the printer is moving. With `after-print`,
clearing the tape restores the head and torn paper edge to their starting
positions. A face without a
`printhead` declaration uses the usual embedded paper rendering.

`printhead` takes the design coordinates of the right stop, where the static
artwork stands. In a landscape face, translate the `paper` rectangle and the
installed paper by the same amount as the head. The engine resolves both
orientations with the same declaration.

### Compact view

`compact X Y W H` names the part of the face that Compact mode shows in
place of the whole face: the display, switches, keys and their legends,
without the case, frame, nameplate and margins. The design size becomes
`W × H`, and the face is laid out, painted and hit-tested inside that
rectangle. For the Default faces, `python3 tools/face_compact.py FILE.face`
prints the rectangle that follows from the face's drawing. That rectangle
starts at the working parts plus about one key gap. Each edge then closes in
to the innermost panel boundary it meets: a rect's side past its outline, a
line, a straight side of a path, or the inside of a path whose sides curve
(a Classic's flared keyboard ring). That drops the bands above a Voyager's
display, a Woodstock's beige border and a Voyager's or Classic's rails. The
edges are then moved so they cut no lettering and leave no sliver. A small
item crossing an edge is taken whole, with the margin stopping at the next
panel boundary; a mark (a `wordmark`-tagged item, or an untagged path of five
or more outlined glyphs in a narrow band, such as the Continuous Memory
script) is always left out. Where the display or a key row is as wide as a
ring (the Spice portrait, the HP-41 portrait), the ring stays. Every text above
or below a key and across it is a legend and is kept, tagged or not, except
letter-spaced lettering (a line of eight or more one-letter texts, a Spice's
nameplate). On a calculator a Panamatik board runs in, the band under the keys
where `np_face_apply_guise` prints the board's name stays in view when the face
has one (a portrait Woodstock: down to the nameplate, less the label's gap).
Last, the left and right margins around the kept parts are made equal: the
looser of the two, or the tighter when the looser is over half a key gap (a
rail left in). `ctest -R face-compact` checks that no legend and no Panamatik
name lies outside any compact view, and pins the rectangles of these faces.
The HP-01 watch's faces have their own: a
rectangle wholly inside the crystal, so neither band nor case shows. A face that also declares a `printhead` may have a
compact rectangle and `compact-group` and `compact-hide` directives (a hidden
group cannot part the head from its paper), but not `compact-move` or
`compact-collapse`, which could. The rectangle may crop the top of the paper (the Topcat
faces keep its lower half): the layout's paper is then the part in view, so
the paper keeps its print line, and the printer and the paper renderer draw
inside the view. Hosts call `np_has_compact`, `np_compact` and
`np_set_compact` (native/face.h). Remember that `np_face_design_width` and
`_height` give the compact size, while `np_face_whole_width` and `_height`
give the whole face's size.

## SVG import and export

`tools/face-svg/` turns a `.face` into an SVG that Inkscape opens (`viewBox` = the design
canvas, one element per statement, live text in the face's own fonts, key hit boxes,
switches and their `when` states) and the edited SVG back into a `.face`, with a small
`NAME.npface.json` for what SVG cannot hold. An untouched face round-trips byte for byte
(all shipped faces, `ctest -R face-svg`), and `preview FILE --size WxH` draws a face
stretched by the rules above. Its README has the statement-to-element mapping, what import
accepts and refuses, and the opt-in browser comparison against `np_render`. The cubic `C`
path command exists for SVG paths.

## The HP-15C face

Changes after the visual review of milestone 2:
- the exchange symbol is composed, as above;
- gold f legends use the bold face in a brighter gold;
- the LCD digits follow the stock `voyager-segments.png` proportions,
  measured in cell units (digit about 15.5 × 24 units, stroke 3.7), with a
  round point about 4.4 across and the comma tail below it.

The 15C's faces are `15c.face` and `15c-portrait.face` in
`pacs/adaptive/faces/15c-adaptive/`, named by `15c.kml` beside them. They are
drawings, not photographs:
- every main, gold f and blue g legend and the CLEAR bracket follow the
  keyboard figure of the *HP-15C Owner's Handbook* (00015-90001, Rev. G,
  November 1985, back cover, PDF page 299; `hp15c-oh-en.pdf` from
  literature.hpcalc.org, SHA-256 `9e7e6709…8f1fa860`, not bundled);
- the LCD segments are Voyager-style slanted, mitred, inset polygons, with
  `h` the point and `i` the comma.

The annunciators use the stock rectangles.

## Skin selection and packaging (milestone 3, core)

- `np_skin_preflight` accepts a face KML. It parses the face and checks its
  fonts, refuses a face KML that also declares images, buttons, a display or
  paper, and charges the design-size buffers against the existing decoded-image
  budget. It reports the model and design size.
- `np_select_skin` also swaps the face object, so a running calculator can
  switch stock → adaptive → stock and keep its machine (tested with a resize in
  between).
- `tools/prepare_models.py` stages `<model>-adaptive/` (KML, face, fonts and
  the model's own NCD) beside every model with an adaptive face.
  The directory name differs from its KML stem, so no frontend takes it for a
  model. It is not yet listed in `models.json` (the Android verifier expects one
  orientation variant per model), so the listing comes with milestones 4–5.
- **Release packaging (0.15 candidate fix).** The listing came with
  milestones 4–5 as each model's `"adaptive"` entry in `models.json`, but
  `tools/verify_android_assets.validate_assets`, which gives `package_web.py`
  and `package_native.py` their file list, did not read it. The APK (Gradle
  packs the asset folder) had the faces; the first 0.15 Web and Windows ZIPs
  had none, and the Web skin menu offered a face that answered 404.
  `validate_assets` now requires each listed adaptive skin's KML, NCD, the
  face its KML names and the fonts that face names under `<model>-adaptive/`,
  rejects a manifest that omits one, a stale NCD, and an `-adaptive` folder the
  manifest does not list. `tools/check_package_skins.py` checks that every
  skin `models.json` offers (stock, variant, adaptive) resolves inside a
  packaged ZIP (`--zip`) or the packagers' dry-run payloads on prepared
  assets (`--calculators`). CTests: `package-skins` (synthetic catalog; fails
  on the old `validate_assets`) and, with prepared assets,
  `package-skins-prepared`.

## Win32 (milestone 3)

`native/win32.c`:
- **Sizing:** window sizing works in design units (`base_width/height`: the
  face's design size, or a bitmap skin's pixels), so the remembered per-model
  scale and View 1×/2× behave as before.
- **No aspect lock:** for an adaptive face the aspect lock
  (`WM_SIZING`) is skipped, so any window shape is accepted.
- **Render size:** `WM_SIZE` calls `np_set_render_size` with the client size
  below the card strip. `fit_scale` does the same, because Windows sends no
  `WM_SIZE` for an unchanged size. The face is therefore always rendered at
  the client size.
- **Drawing and input:** the existing paint path draws it 1:1, with no
  Lanczos, and pointer mapping is the identity.
- **Small windows:** sizes the face refuses (a side below 64 px) keep the
  previous render size, which the normal scaling path then fits.

Windows runtime check (`tools/test_windows_adaptive.ps1 [-Model M]`; since the
0.15 packaging fix it starts with no calculator and opens the skin from
File → Choose Calculator, which must list "HP-M Adaptive (experimental)" right
after the model; run it on an extracted release ZIP; it is copied to `%TEMP%`, child APPDATA/LOCALAPPDATA redirected,
HKCU 15C scale backed up and restored, own windows only, no clipboard),
`nonpareil.exe` SHA-256 `6134c41c…c0e0a828`, and again after rebasing on
`0ffb3578…339ca1b5`, 9/9 checks each:
- client sizes 900×350, 558×600, 558×350, 1116×700 and 300×188 are accepted
  exactly (no aspect lock);
- mouse clicks at the stretched key centres compute `← 2 ENTER 3 +` = 5 at
  900×350, then `3 +` = 8 at 558×600;
- 20 alternating 1280×800 ↔ 1920×1080 resizes average 44.9 ms and
  54.9 ms each in the two runs. That includes Windows' window management and
  the synchronous repaint, seen from outside the process; the core resize
  alone is about 25 ms.

**The client-area captures are pixel-identical to the Linux native renderer
in the same state** (0 differing pixels at 558×600, 558×350, 1116×700 and
300×188), so MinGW and Linux
builds rasterize identically and Win32 draws the face 1:1. Select skin
through the file dialog was not driven on Windows; its core transaction is
covered by `face-app-15c`.

## Android (milestone 5)

- **Discovery:** Android finds skins by scanning `<model>-<label>/<model>.kml`,
  so the staged `15c-adaptive/` already appears under Select skin. Its title
  is "HP-15C Adaptive (experimental)", and choosing
  it allows any rotation (`SCREEN_ORIENTATION_FULL_USER`).
- **JNI:** adds `adaptive(h)` and `setRenderSize(h, w, h)`.
- **Drawing:** `Calculator.onDraw` computes the free area (insets and action
  bar) first. For an adaptive face it re-renders the core at exactly that
  size, reallocates the bitmap when the size changes, and draws it 1:1, so
  touch mapping is the identity. Bitmap skins keep their uniform fit.
- **Label:** the skin is "HP-15C Adaptive (experimental)" everywhere: the
  Android title and Select skin, the Win32 window title and Choose Calculator
  (an entry after the stock HP-15C, tested by CTest `known-scan`), and the web
  skin menu. There are no nested parentheses. The milestone 5 device run used
  the earlier, longer label; the label change was verified by host and web
  tests only. Since 0.14 the labels use the catalog's friendly names
  ("15C Adaptive (experimental)", "15C Extended Memory Adaptive
  (experimental)"); each is the adaptive KML's title, which every frontend
  reads.

Device check on an Android emulator (x86_64), with these rules:
- `org.nonpareil.nativecalc` was absent before, so it was uninstalled
  completely after every run;
- rotation was restored to the recorded 0/0;
- the Emu71 package was not touched;
- a Google Messages "Application Not Responding" dialog was answered with
  Wait (logged), never stopped or disabled.

`tests/android/AdaptiveFaceTest.java` through `test_adaptive_face.py`,
run 6, all checks pass:
- the face is drawn 1:1 at the free area in landscape (1920×765) and, after a
  real rotation, portrait (1080×1584);
- **the device frames are byte-identical to the native renderer at both
  sizes** (`np-face-test render-one`, `run6/native-compare.txt`);
- touch `ON ← 2 ENTER 3 +` at the stretched key centres gives 5 in portrait;
  rotating back to landscape keeps X, and touch `3 +` gives 8.

What failed in runs 1–5:
- runs 1–4: the Messages ANR dialog held window focus, so injected touches
  were refused or the window never got focus;
- run 4: the test's own Wait lookup needed `FLAG_RETRIEVE_INTERACTIVE_WINDOWS`;
- run 5: my display-number parsing was wrong.

None of these was a product failure. The frames already matched native from
run 1.

## Web (milestone 4)

- **Manifest:** `models.json` lists the face beside a model as
  `adaptive: {variant: "adaptive", display_label: "HP-15C Adaptive (experimental)", files: [...]}`.
  It sits apart from `variants`, which stays one orientation per model for
  the Android verifier. The skin menu offers "HP-15C Adaptive (experimental)". Opening or
  switching to it stages the listed files (KML, NCD, face, fonts) in MEMFS
  and goes through the unchanged native open and skin-selection
  transactions.
- **Bridge:** ABI `0x4e505703` adds `npw_adaptive`, `npw_design_width/height`
  and `npw_set_render_size`.
- **Rendering:** the page never CSS-scales an adaptive face. Its CSS size is
  the design size × the zoom preset, or whatever the corner handle sets; the
  handle stretches it freely in both axes. The core renders it at CSS size ×
  `devicePixelRatio`, and the canvas backing equals that render, so it stays
  sharp on high-DPI screens. The existing `canvasPoint` mapping (canvas pixels
  per on-screen pixel) is then the identity in device pixels. Browser zoom and
  display changes re-render through the window `resize` event.
- **Stock skins** keep the CSS-scaled path unchanged.

`tools/test_web_adaptive.py` (Playwright Chromium), 18/18:
- the skin menu lists the face; the stock skin is CSS-scaled; choosing the
  face renders 1116×700 device pixels at the default 2×;
- **at the six PoC sizes the canvas pixels equal the native `np_render`
  frames** (SHA-256 of the BGRA bytes; `tests/face-15c-render.txt`, also
  checked natively by CTest `face-render-15c`);
- a real drag of the corner handle gives a non-uniform 900×350 face, again
  equal to native;
- mouse clicks at the stretched key centres compute 5 at 900×350 and 8 at
  558×600; switching back to the stock skin keeps the machine (8.0000) and
  its CSS path; no page errors;
- at `devicePixelRatio` 2, a 558×350 CSS face renders 1116×700 device pixels
  equal to the native 1116×700 frame, and mouse arithmetic works.

## Rasterizer and fonts (milestone 2)

`native/face_raster.c` is dependency-free:
- **Shapes** are filled with signed-distance coverage
  (`clamp(0.5 − distance, 0, 1)`): exact rounded-box distance, a smooth
  ellipse estimate, and capsule distance for lines. Interior spans are written
  directly, so cost scales with edge length, not area. Vertical gradients
  and strokes are supported.
- **Text** uses the vendored `stb_truetype` v1.28 (`third_party/stb`, commit
  `9f755b6`). Glyphs are rasterized per draw at their exact sub-pixel pen
  position, with kerning. A text item's `y` is the centre of the cap height
  (the font's `H`), so legends stay centred on keys at every scale.
- **Composed glyphs**: DejaVu's U+2277 (≷) overlaps its chevrons and reads
  as ≥ at legend sizes, which changes the meaning of `x≷y`, `x≷` and
  `Re≷Im`. The rasterizer draws it as HP prints it: `>` stacked above `<`,
  each at 62 % size, centred on ¾ and ¼ of the cap height. The font must
  then contain `>` and `<`, and the subset tool adds them.
- **Annunciators** are drawn as text into the annunciator layer. `np_render`
  still thresholds that layer (alpha above 128 and dark), so annunciator
  edges are binary, as for bitmap skins.
- **Segments**: polygons are point-sampled at 4× the resolved cell in
  exact colours. The unchanged `segment_coverage.c` averages them into
  16-level coverage.
- **Determinism**: blending is integer, and `native/face.c` and
  `face_raster.c` are compiled with `-ffp-contract=off` (no fused
  multiply-add on arm64/Android), so a face gives the same pixels in every
  build. The `-O0`, `-Os` and Emscripten builds match the same golden hashes.

The face names its fonts. `np_face_load` reads them (at most 4 MiB each)
and refuses a face whose fonts do not parse or lack a glyph for any
character it prints. The 15C face uses subsets of DejaVu Sans Condensed
(regular and bold, about 18 KB each, 80 characters) made by
`tools/subset_face_fonts.py` from the recorded fonts-dejavu-core 2.37-8
files. The licence (Bitstream Vera, DejaVu changes public domain) is in
`third_party/dejavu/LICENSE` and `LICENSES/DejaVu-Bitstream-Vera.txt`, and
provenance in `third_party/dejavu/README.md`.
(Since November 2026 the faces use subsets of TeX Gyre Heros instead:
`third_party/tex-gyre-heros/README.md`.)

## Tests (milestones 1 and 2)

- `face-resolve` (`np-face-test resolve`), at 558×350, 1116×700, 2232×1400,
  900×350 (×1.61 horizontal), 558×600 (×1.71 vertical) and 300×188:
  - scales and `s = min`;
  - every key within 1 px of its per-axis stretch, on canvas, no overlaps;
  - all 118 legends at exactly size × `s`, with anchors per axis;
  - radii and strokes × `s`;
  - LCD cells uniform and inside the glass, annunciators inside the glass;
  - letterboxing beyond both aspect limits;
  - size limits;
  - eleven malformed descriptions rejected with messages.
- `face-app-15c` (`np-face-test app`): stages the face with the prepared
  15C NCD. At every size:
  - `ON ← 2 ENTER 3 +` by pointer gives `5.0000`;
  - the centre of all 39 keys and a point 30 % in from each key's corner
    press that key (78/78);
  - horizontal and vertical gaps press nothing.

  Live resizing through all six sizes keeps X. The state is
  interchangeable with the stock bitmap skin both ways: stock restores the
  adaptive 5, adds 3 by its own geometry, and the adaptive skin restores
  8. Bad sizes keep the previous size, and bitmap skins ignore render sizes.
- `face-assets` (`tests/test_adaptive_face.py`):
  - every key's main, gold and blue legend matches, string for string,
    `tests/hp15c-keyboard-legends.tsv`, an independent transcription of
    the handbook figure (it caught `RAN #` versus the figure's `RAN#`);
  - legend contrast is at least 4.5:1, from gold on the panel 8.1:1 down
    to dark ink on the blue g key 5.0:1;
  - the LCD segment polygons are pairwise disjoint (8×8 samples per cell
    unit).
- `face-resolve` also refuses a face that prints a character missing from its
  font (U+20AC with the 15C subset), and accepts the composed `x≷y`.
- `face-pixels` (`np-face-test hashes`): FNV-1a hashes of the face,
  annunciator and segment-chart buffers at the six sizes equal
  `tests/face-15c-pixels.txt`. The test runs natively and, in the WASM
  build, under node (`-sNODERAWFS`), so native and WASM produce identical
  pixels.
- Text aspect, the acceptance criterion: five reference legends (bold
  `SIN`, `RCL`, `15C` and gold `HYP`; regular blue `LSTx`) are rendered alone.
  Their ink aspect σx/σy is averaged over a 4×4 grid of sub-pixel
  placements, with the pixel footprint (1/12 px²) removed. At every size
  it matches the 1:1 render within 2 %. Results: 0.00 % at 900×350 and
  558×600 (stretching never changes the glyph raster), 1.90 % / 1.92 % at
  2× / 4×, and 0.53 % at 300×188. Against a near-ideal 8× render the 1:1
  legends deviate by up to 2.43 % (bold `RCL` at 11 px). That is
  small-text rasterization, identical with or without stretching.
- Resize: `np_set_render_size` to 1920×1080 takes about 25 ms (worst of 5)
  in the optimized (MinSizeRel) build: paint 15 ms, segment chart 1.5 ms,
  then coverage and swaps. Debug builds take about 77 ms. The 50 ms bound is
  asserted on the thread's CPU time, in optimized non-sanitizer builds, and
  `face-app-15c` is `RUN_SERIAL` like `resample-performance`. A gate at
  `a8cd1d1e` failed this check: it read 59 ms wall time while the full suite
  ran at `-j8`, against 27–32 ms alone. The segment chart now skips polygons
  whose bounding box misses the sample, so it is 4× faster with identical
  pixels.

## Voyager family (after the PoC)

The faces now cover the HP-10C, 11C, 12C, 15C and 16C. The extended-memory
15C-192 and 16C-EXTENDED share their parent's face.
- **What differs.** Each model has its own:
  - legends from each Owner's Handbook keyboard figure;
  - the LCD badge;
  - bracket headings as (row, first column, last column, label);
  - the band tint. The 12C takes the stock gold background's tint.

  The key layout is identical across the models. The 10C has one shift and
  P/R where the g key would be. A variant that looks like its parent has only
  a KML beside its parent's face (`15c-dmstyle.kml` in
  `pacs/adaptive/faces/15c-adaptive/`). `prepare_models` stages the faces that
  the KML names.
- **Legends.** `tests/hp<model>-keyboard-legends.tsv` holds an independent
  transcription of each figure, made by a separate reader from the figure
  alone, with `bracket` rows for the headings. `face-assets-<model>` compares
  every key's main, gold and blue legend, and every heading's label and
  span, string for string. The 12C legends that are only partly legible in
  the scan (Nⱼ, x̂,r, ŷ,r, and the D.MY/M.DY dots) take their spelling from
  the handbook's text layer, as the TSV notes.
- **Small text.** Text drawn below 16 px is rasterized at 4× and
  box-filtered (`glyph_small`). stb_truetype's direct rasterization had put
  8 px badges up to 4.3 % off their outline's aspect. That broke the 2 %
  text-aspect criterion for the 10C and 16C at 300×188. Shapes and larger
  text are unchanged. The 15C goldens were renewed.
- **Tests per model.** CTest runs `face-resolve-<model>`,
  `face-pixels-<model>`, `face-assets-<model>` and `face-render-<model>`
  per face, and `face-app-<model>` per model, variants included. The app
  test checks each model's display: 5.0000 at FIX 4, 5.00 on the 12C, and
  "5 h" on the 16C in HEX.
  - The text-aspect reference legends are the 15C's five (SIN, RCL, the
    badge, HYP, LSTx) plus STO and CLEAR; each face measures the ones it has,
    at least five.
  - `known-scan` checks that every staged face is listed in Win32 Known
    Calculators, right after its stock skin.
  - `tools/test_web_adaptive.py --model <model>` runs the browser checks.
  - `np-face-test render-sequence` replays the Win32 runtime script
    natively, for the pixel comparison with the Windows captures.
