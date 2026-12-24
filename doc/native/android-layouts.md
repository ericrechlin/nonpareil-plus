# Android adaptive layouts and custom skins

Android provides
selectable alternate-orientation skins for bundled models and a bounded ZIP
installer for custom calculators and skins. Keys, LCD, annunciators, the
full-screen tool pager, pause and lifecycle behavior are unchanged: a
skin only re-places geometry.

## Full-screen tool pages

With the side pane closed, swipe left to move from the calculator through the
available side-pane tools in order. The back label comes first, followed by
Printer, HP-41 Modules (HP-41s), Program Memory,
Card Library, Program Library and Debugger.
Swipe right to go back.

## HP-41 printer in the side pane

Attaching an 82143A adds Printer immediately after Back Label. The selected
tool stays open when the printer is attached. Detaching it while Printer is
selected returns to Back Label. The tab shows the live dot-matrix tape. The
Printer paper menu opens the tab when the side pane is open.

## Generated variant layouts

`tools/layouts.py` re-flows a prepared model directory into a variant for the
opposite orientation:

```sh
python3 tools/layouts.py --model android/app/src/main/assets/calculators/15c \
    --orientation portrait
python3 tools/layouts.py --model android/app/src/main/assets/calculators/41cv \
    --orientation landscape --scale 2
```

The variant is a self-contained sibling directory `<model>-<variant>/`
holding `<model>.kml` (physical keyboard banks repositioned; scancodes, LCD
segment definitions preserved; display-space geometry and annunciator ink
scaled together for the enlarged HP41 LCD),
`<model>.ncd` (copied so the loader's basename-derived NCD lookup works),
the key art (optionally scaled) and a generated GPL-2 background panel.
Because the KML/ncd basenames match the stock model, **state files are
interchangeable between the stock skin and every variant** — proven by
`tests/layout_models.c` (`np-layout-test`, ctest `layout-models`): keys
register, the display reacts, and a state saved on the stock skin restores
and keeps running on the re-flowed skin for every prepared model.

All 39 prepared models have an opposite-orientation variant. Tall calculators
place their function/ENTER bank beside the complete numeric/operator bank;
Topcat desktop models stack those physical banks. Original key proportions,
shift legends, operator columns, wide zero and tall ENTER/plus keys stay intact.
Voyager portrait layouts retain their two five-column halves. HP-10 keeps its
separate function and numeric banks; HP-01 uses a conventional 789/456/123/0
numeric block below its watch controls. HP-65/67 drawn keys retain their source
art and below-key legends. These are alternate interfaces, not replicas of
physical landscape calculators.

Variant identifiers remain `portrait`/`landscape` for saved preferences and
Auto selection compatibility. Manifest `orientation` retains those machine
values; `display_label` provides **Vertical**/**Horizontal** for frontends.
A frontend can label stock using its canvas aspect ratio without renaming any
model or skin path. This metadata does not itself change a frontend's chooser.

`np-layout-render-test <prepared-directory> 39 [preview-directory]` verifies
all digit positions form contiguous conventional rows/columns, every scancode
command remains identical, key hitboxes are reachable, and display/annunciator
pixels are unchanged except the uniformly enlarged HP41 display. It also clicks the generated HP-35 and HP-41CV layouts
at their real key coordinates and checks `2 ENTER 3 + = 5`. The optional preview
directory receives native-rendered PPMs for contact-sheet review. The separate
`np-layout-test <prepared-directory> 39` checks stock/variant state interchange.

## Compact generated geometry (November 13)

Generated skins omit the redundant model-title strip. Ordinary LCD-to-key
clearance is 16 pixels; switch footers reserve their measured control-strip
height rather than a fixed 100 source pixels. Keyboard banks retain their
physical row/column relationships, labels, scancodes and image-sized hitboxes.

Horizontal HP41 C/CV/CX places the numeric bank below the LCD in the right
column. The bottom edges of the actual key faces align with the left bank,
independent of each crop's legend padding. The 254×48 LCD becomes 508×96;
digits and annunciator rectangles double in both axes. Original segment-image
coordinates and colors stay unchanged, and live glyphs are rasterized by the
native renderer. Annunciator ink in the faceplate is replicated exactly 2×.
The right column widens to fit the LCD. No frontend or simulator changes are
needed, and state filenames/basenames stay unchanged.

For HP65/67/97 the first keyboard bank carries the source switch strip and
card-label region together. HP65 requires the canonical 320×680 source with
A–E at y185; this preserves its y124–181 card band below RUN/WPRGM. HP67 uses
y124–168 above A–E at172; HP97 uses y132–165 above A–E at169. These source
regions are transformed with their bank, leaving a four-source-pixel gap
before the keys. Generator metadata supplies `card_band` as `[x,y,width,height]`
and `card_function_centers` as five actual A–E key centers in generated canvas
pixels. The smallest band (97) is 66 generated pixels tall: two 33-pixel
rows allow 25-pixel text with four-pixel insets per row. Runtime renderers
remain responsible for fitting their title/ID and labels into these bounds.
These are bank-relative locations, never equally divided screen
columns. This metadata does not itself implement a frontend card overlay.

The November 13 checkpoint passed 39/39 geometry checks, 39/39 native render
pairs, and 39/39 state-interchange pairs using canonical HP65 dependency
`3b2a45b` (`e6d906b`) plus verified default legends `822d2a2` (`f178bb8`), HP80 mapping `1aaeb41`, and HP19C fourteen-digit
display `b4ebc42`. Dedicated HP80 CHS and HP19C positive/negative exponent
checks also pass on both stock and generated variants. All 39 native previews were reviewed as a contact sheet,
with HP41CV, HP65/67/97 additionally inspected at full size. Generated KML and
native preview hashes are pinned in compact-layout-evidence.json.

Focused host-only reproduction (use freshly prepared canonical assets):

```sh
python3 tools/test_generated_layout_geometry.py build/compact-calculators
cmake --build build/layout --target np-layout-render-test np-layout-test
mkdir -p build/compact-previews
build/layout/np-layout-render-test build/compact-calculators 39 build/compact-previews
build/layout/np-layout-test build/compact-calculators 39
```

The geometry test regenerates all 39 variants and checks the HP41 bank
translations/alignment, enlarged display bounds, card-band clearance from
switches and A–E, and byte-identical NCDs. The native tests exercise all key
centers/corners, unchanged scancode commands, conventional numeric clusters,
real pointer arithmetic, display patterns and stock/variant state interchange.
Native PPM previews use an explicitly injected all-segments/annunciators test
pattern rendered by the same headless engine, not a claimed ROM result; device/GUI
acceptance remains separate and is not implied by these host checks.

## Skin selection and rotation

`MainActivity` resolves the KML per model through a skin chooser:

- bundled/generated variants: `files/calculators/<model>-<label>/<model>.kml`
- imported skins: `files/skins/<model>-<label>/<model>.kml`
- stock: `files/calculators/<model>/<model>.kml`

Menu **Select skin** offers Auto, Natural and installed skins with human
Horizontal/Vertical labels. Machine IDs and existing saved preferences retain
`portrait`/`landscape`. Native KML `orientation "horizontal"` or
`orientation "vertical"` is authoritative; older skins infer orientation from
the background canvas dimensions.

Auto follows the stock/generated pair. Imported skins named, for example,
`15c-blue-horizontal.kml` and `15c-blue-vertical.kml` form the `blue` family;
legacy `-landscape`/`-portrait` suffixes also work. Install each flat ZIP as
usual. The chooser lists a complete custom family once as “blue (follows rotation)”.
Selecting it remembers an existing skin ID and uses the matching member on
rotation; older preferences pointing to either member retain their meaning. Two members declaring the same
orientation are rejected instead of choosing one arbitrarily.

Natural selects stock and fixes the activity to its native orientation. A
custom family with only one orientation does likewise; it is never split or
reflowed automatically. A complete pair follows device rotation while respecting the Android rotation
lock. Orientation
requests occur only after a successful model/skin transaction and only when
the requested mode changes. Rotation retains the normal saved pause/page/state
lifecycle.

Explicit same-model selection changes only the native presentation resources;
the live simulator, debugger, printer paper and peripheral links stay intact.
See [live skin selection](skin-selection.md). Activity recreation on rotation
continues to save/restore the model's session.

## Bundle installation

Menu **Install calculator or skin…** accepts a flat ZIP (SAF document):

- full calculator: `id.kml` + `id.ncd` (+ art) → new model under
  `files/calculators/id/`, id `[a-z0-9][a-z0-9-]{0,31}`, KML/ncd basenames
  must match;
- skin: a single KML without NCD whose `model "X"` names a known model →
  `files/skins/X-label/` as `X.kml` plus its images. Nothing of the model's
  NCD is copied: the skin runs on the app's own ROM (the core's
  `np_open_rom`), so state files stay interchangeable. The shared parser
  also accepts the 0.78/0.79 skin grammar.

`CalculatorBundle` follows the V41Bundle safety rules: no paths, separators,
colons or control characters in entry names, ≤240 bytes, ≤200 entries,
per-type size caps (KML 256 KiB, NCD 2 MiB, PNG 8 MiB, 64 MiB total),
case-insensitive duplicate rejection, ZIP magic sniffing. Additionally:

- PNG dimensions are validated from the IHDR header (≤4096×4096) and every
  `image`/`bitmap` reference (comments stripped, keywords case-insensitive,
  counted with multiplicity) fits an aggregate decoded-memory budget —
  many references to one large image cannot amplify into an unbounded
  native decode;
- before any trial open, the shared `np_skin_preflight` (native/app.h)
  parses the KML with the same lexer as the loader and enforces flat image
  names plus its own conservative memory budget; the parsed model must
  agree with the installation plan;
- extraction goes to a fresh temp directory in a try/finally: the bundle is
  preflighted, then **trial-opened** through the normal loader, the trial
  handle is closed on every path, and only a successful open is renamed
  into place (retain-only-after-accept); failures are reported with the
  preflight diagnostic or `openError()` and the temp directory always
  removed.

## Tests

- `ctest -R layout-render`: compares the stock and variant LCD and annunciator
  pixels (scaled geometry, sampled segment masks, replicated annunciator ink,
  and area-averaged native antialias coverage for HP41), checks artwork and hitbox bounds, and taps each key's center and four
  corners through the real pointer handler. The CPU is stopped for these
  independent geometry probes; arithmetic acceptance is a separate test.
- `ctest -R layout-models` (gated on generated assets): loads the
  all expected variant pairs, exercises keys, verifies state interchange
  and canvas geometry, then walks every generated variant directory and
  proves stock→variant state interchange with a RAM sentinel (or a plain
  save/restore round trip on models whose RAM is too small for one).
- `ctest` after `prepare_models.py` registers each variant under its own ID
  (`model-<model>-<label>`, `debugger-<model>-<label>`), so stock and
  variant suites run side by side without name collisions.
- `tools/test_android_bundle.py` additionally compiles and runs
  `tests/java/CalculatorBundleTest.java` on the host JDK: accepts valid
  calculator and commented-reference skin bundles; rejects unknown models,
  traversal references (spaced, adjacent-token and legacy `Bitmap` forms),
  reserved skin labels, oversized images, oversized archive copies,
  case-insensitive duplicates and KML/NCD mismatches.
- `tools/test_android_paper_cells.py` (CTest `android-paper-cells`) compiles
  `PaperCells.java` with `tests/java/PaperCellsTest.java` on the host JDK:
  with the HP printer font on, the cells the font draws are emptied from the
  tape's dots (seven columns, eight ink rows) and nothing else is; enlarged
  eight times, no blur of those dots remains about the cells.

Generated skins with a source `paper` block reserve a separate recent-paper
header above the LCD, outside all keys and switches, and rewrite its geometry.
The generated global block declares its explicit horizontal/vertical
orientation. Printer output remains the live simulator paper buffer.

## Device acceptance

With the matching APK installed and exclusive emulator ownership:

```sh
python3 tools/build_android_hierarchy.py --sdk ~/opt/np-android-sdk --output /tmp/np-fastdump.jar
python3 tools/test_android_pairs.py --serial emulator-5580 \
  --hierarchy-jar /tmp/np-fastdump.jar --output /tmp/np-pairs-evidence
```

This opt-in test uses actual Android taps and native inspector numbers for
HP-35/41CV arithmetic and rotation, paused debugger/page continuity, custom
pair installation through SAF, unpaired/Natural orientation locking, Maximum
speed selection, and capability menus for 15C/41CV/65/97/01/21. It saves and
restores existing states, preferences, installer cache and rotation settings;
it leaves the app stopped. The helper is test-only and is not part of the APK.
