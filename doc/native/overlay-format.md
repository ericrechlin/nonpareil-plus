# Keyboard overlay format (`.nov`)

An overlay relabels a keyboard faceplate, the printed area around the keys, and the tops of
keys it names. View > Overlay (shown while an HP-41, HP-75 or a Voyager is open) picks one of the
overlays of that keyboard family in the overlay library, or **Browse...** to a file in this
format.

The format, and the index that makes the library, are documented for users in
[nui/overlays/README.md](../../nui/overlays/README.md), which ships as
`overlays/README.md` in the Windows and web packages. This note covers how the shipped
overlays are made and checked.

## The overlay library

The overlays are files, not part of the program. `nui/overlays` holds a folder per family
(`41/`, `voyager/`, `75/`) of `.nov` files and `overlays.xml`, the index the menu is built from (a
`<family>` per folder; the menu shows the family of the model in use, and an entry's
`models` narrows it to some models of the family); it is the runtime tree
too, shipped as a top-level `overlays/` folder beside `nonpareil.exe` and `index.html`, and as
`assets/overlays` in the APK (copied to the app's files at first start).

* Windows reads `overlays\overlays.xml` beside `nonpareil.exe` once at startup, before a
  calculator opens. A missing or broken index leaves Default and Browse... and shows the reason,
  grayed, in the submenu.
* The web page fetches `overlays/overlays.xml` and every file it lists into the core's file
  system before the first HP-41, HP-75 or Voyager opens.
* Android opens `files/overlays/overlays.xml` at startup. Before it opens a calculator it
  copies the user's `.nov` files from the app's external `overlays` folder into
  `files/overlays/mine` and, when there are any, opens `with-mine.xml`, the index with a
  My Overlays group in each family that has one (logged as `User overlays: ...`).
* The core (`native/overlay.c`, `np_overlay_library_open`) reads the index, takes each menu
  name from the file's `name` statement, and reads a file when it is chosen. A saved state
  keeps the overlay's path without `.nov` as its ID.

`tools/overlay_library.py index` writes `overlays.xml` from the `.nov` files (for the 41,
Alpha, Alarm Catalog and Stopwatch first, then the Application Pacs, Other HP Modules and
3rd Party folders; for the Voyagers, the Aviation Pac's overlay and the Finance Pac's, for the 15C);
`prepare_models.py` stages the folder beside the calculators and records its
inventory in `models.json`, which the packagers check.

## Placement of the shipped overlays

The HP-75 overlays use the physical key codes in
`tools/hp75_face_geometry.py`. The Default face and Large Screen share
those keys and the same keyboard font. The Collapsed variant keeps the
overlay selection for the next view that shows the keyboard. The Text Formatter's
reference card's legends are set in Nonpareil Heros with vector strokes for the quote
over 2. The menu suggests the Text Formatter, VisiCalc and Diagnostic ROM overlays for
those ROM images when they are plugged in.

`tools/make_hp75_overlays.py` writes the other three HP-75 overlays (`75/data-comm.nov`,
`75/diagnostic.nov` and `75/visicalc.nov`) from `tools/overlay_sources_hp75/*.json`;
`--check` fails if a `.nov` file differs from its source. The VisiCalc and Data Comm cards are
read from scans (named by SHA-256 in their sources, which are not needed to run the tool):
the source holds the 64 key cutouts of the card and every word, symbol and drawing as
measured on the scan, in its pixels. Each is placed relative to the cutout it is nearest to, so a
legend stands over its key as on the card; a legend printed up the gap between two keys keeps its
place in the gap, as the face's keys stand closer than the card's cutouts. Sizes follow the
key's height and widths the keys' pitch. The VisiCalc name is lettering in the keyboard font (a `lettering` entry
of its source: the text, its left edge, the middle of its capitals and its width, in design pixels); the face's
fonts carry the glyphs of the overlays in `nui/overlays/75`. For a new card's letters, run
`tools/subset_face_fonts.py` with the HP-75C's faces and all overlays of that folder. A source with
`row_rule` places a legend on the row its height belongs to and sets the shifted symbols on their row's line of
capitals, each with its ink centered on it, and sizes a stacked word so no letter is taller than 0.85 of the
distance to the next; `top_clear` keeps the capitals of the top row's legends on the plate. The quote, brackets and arrows are drawn as lines, and the Diagnostic ROM's source is a table of
legends by key and ink, with its name at the upper right.

The built-in 41 overlays are placed for the bundled portrait face: every legend is centered over its
key, nothing extends past the keyboard ring and no text sits over a key well. On the landscape faces
(the bundled landscape face and the horizontal 41C), where the keys stand closer, the core fits them
when the overlay is shown (`fit_plate` in `native/overlay.c`): a legend that would run into a key, the
ring or another legend is drawn smaller, down to 4.5 design pixels, keeping its edge nearest the key
(the legends of one key together), and a name in a gutter stays centered in it; a label beside the last key
of a row that would run into that key moves to the middle between the key and the ring. Lettering in the
ring's line under the bottom row that would run into its key's well first moves down, clear of it, where the
ring leaves room, and is made smaller only if it still must. The portrait face is never changed by this.

On a face with narrower keys or gutters, or with the keys in another order, the core also keeps lettering apart
that covers each other or a key there:

* Texts of one key set from their left or right ends (a name and its subscript, LSTF/16x) move apart.
  Two functions with no room side by side over the narrow landscape ENTER stand on two lines, the left one above
  (SandMatrix's PMTM and MATDIM).
* The label right of one key and the label left of the next, in one gutter, each take their key's half of it. Where
  the overlay's own line runs up the gutter through a label, the label stands on its key's side of the line. A label on a
  filled `rect` of its own stays on the line.
* A word drawn as outlines beside a key (turned to read up the gutter) moves to the middle of the gutter if it runs into a key.
* On a landscape face, whose keys are all of one width, the labels in a gutter move together to its middle where they would
  run into a key or stand nearer to the next key than to their own (in portrait the number keys are wider and further
  apart). They stay where the overlay draws a line up the gutter or a sign, as an integral, beside them.
* A legend below its key that would stand on the legends over the next key goes beside its key, at its foot.
* Beside the landscape ENTER, one key wide, `DX` past 1 counts in the width ENTER has on the portrait face, so a
  word or mark there keeps its size. Lines and frames do not.
* The overlay's name is made up to 30% smaller where a legend under the bottom row stands at its end.

A line that turns a corner between two rows can name the lower row's key for its lower point: in portrait
both points lie on one vertical line, and on a landscape face, where that key is in another column, the line runs along the
gap between the rows instead of across the keys (SandMath's and SandMath-IV's blue line).

A legend that the card prints off its key's center on purpose is marked by a comment line
`# off-center: WHY` just before its statement. The
core ignores it like any comment; the fit check (`np-overlay-test fit`) leaves only the marked legend out of
its key's centering and still checks it for everything else.

Legends on one baseline leave at least six face design pixels of horizontal space. For legends
on different keys, the same minimum applies between the nearest edges or corners of their ink
boxes. Parts of a single legend can sit closer together, as with a
subscript or a slash joining two functions. When two functions need more room on a narrow key,
they can be stacked and centered individually.


## Sources and tools

* The `.nov` files in `nui/overlays/41` are the source of the HP-41 overlays and are edited there.
  `np-overlay-test fit` checks the result on the faces.
* A `.nov` file's `# Overlay image:` line gives the attribution of the image it was read from: "hp41.org" for
  HP's overlays and for a third-party module's whose row in `roms/41-modules/hp41org-modules.tsv` marks an
  overlay. The other third-party overlays have none.
  An overlay transcribed from a scan on a module's page on hp41.org (CAB41, GMAC, IMS System-4, Ladybug,
  LandNav, MINDEF MORTAR, Speed Machine II, VALPAC, Dare2Compare) names that item in its opening
  comments. A drawing whose names are printed on its keys (Dare2Compare, ROMED; the Speed
  Machine's photograph of its keys) has each key's names over the key, as the HP-41 faces do not mark the
  printing on their keys for an overlay to replace.
* The HP-41 overlays take the 41's own look: the face's ring (gold on the 41CV and 41CX, silver on
  the 41C), never an `edge`; on a black or near-black card no `plate`, so the face's own; on a dark card the
  shifted legends' gold, yellow and orange, and the blue, as the face's `gold` and `blue` (`color ... face`);
  and the card's printed name in the ring (`ring`, in the ring's color, at the size of the face's blue
  legends); `tools/overlay_library.py index` writes `overlays.xml`;
  the HP-41 faces' keyboard fonts carry every legend's glyphs (`tools/subset_face_fonts.py` takes the
  overlays after the faces), and `tools/embed_hp41_keyboard_fonts.py` embeds the 41CX's in the app (`native/hp41_keyboard_fonts.c`). A faceplate
  pac carries the keyboard font subsets it was built with, which can lack a glyph added since: on such a face an
  HP-41 legend with a character the face's font lacks is drawn in the app's own keyboard font instead, and only a
  character neither font has makes the overlay refused.
* `tools/make_voyager_overlays.py` writes the HP-15C Aviation Pac overlay from a photograph of the
  overlay as produced: its gold names replace the face's gold legends over A to E and the number keys
  (`keep legends`, `unlabel`), its blue names the blue legends on the fronts of 4 to 9 (`relabel KEY
  front`; 6's is two lines, `front-0.55` and `front+0.55`), and the pac's name, HP 15C AVIATION PAC, takes
  the wordmark's place in its lettering (`ring wordmark`). It also writes the Finance Pac overlay, from a picture of the card: its gold names replace the face's gold legends where they stand, its blue names
  replace the blue legends on their keys' fronts (`relabel KEY front`), and HP 15C FINANCE PAC takes the
  wordmark's place (`ring wordmark`). The Voyager faces
  tag their legends, key tops and fronts and the wordmark for this, and their fonts carry the overlays' glyphs.
* `tools/make_laitram_overlay.py` writes the Laitram XQ2 overlay (`41/3rd-party/laitram-xq2.nov`), the one
  with a board (`board`, `button`: the XQ2 is a pad of sixteen buttons over the whole keyboard). Its source,
  `tools/overlay_boards/laitram-xq2.json`, holds its transcription from Eric Rechlin's 600 dpi scan of the
  overlay (by SHA-256), credited as the art's source: the plate's geometry measured on the scan, every word
  read by eye, the outline of the XQ logo, and the 41 key each button presses, read from the back (a bump
  under each button, in hp41.org's photographs of the module item) and checked against the XQ2 module,
  which reads those keys as the pad's. `tools/trace_logo.py` traced the logo from the scan's largest one,
  in as few cubic curves as follow it; the script draws that one outline at all three of its sizes, and
  the buttons and listings in the keyboard font, measured with `tools/face_fonts.py` (√x is the keycap
  glyph), with the symbols it lacks (the SHIFT triangle, the arrows, the operator marks) as paths. Every
  word is at the scan's height; one the font sets wider than its cell is condensed (`xscale`), never made
  smaller. Its plate is the face's own (`plate`), which the board fills inside the ring.
  `np-overlay-test fit` leaves a board out (nothing is placed over the keys);
  `overlay-builtins` checks it on every 41 face (each button inside the keyboard ring as the ring's outline
  runs, the buttons filling the ring, the other keys there hidden) and `overlay-board` presses its sixteen
  buttons through the app, with the module.
* `tools/overlay_render.py OVERLAY.nov [--photo IMAGE]` renders an overlay on the face beside its photograph
  (uses `build/native-small/np-overlay-dump`).
* `ctest -R overlay`: `overlay-parse`, `overlay-scale`, `overlay-builtins`, `overlay-app-41cx`,
  `overlay-voyager`, `overlay-board`, `overlay-library`; and, release-only (`-DNP_RELEASE_TESTS=ON`), `overlay-sources` and `overlay-fit`, which runs `np-overlay-test fit`
  over every built-in 41 overlay on every 41 layout, after the core's fit, and fails on a portrait legend that
  is not centered over its key, extends past the keyboard ring, sits over a key well, overlaps another, or
  leaves too little space between legends. On a landscape face, and for a legend at the smallest size, these
  are notes (`--strict` fails on them, and on a legend a line of the overlay crosses; `--csv` for a table of
  every legend).
