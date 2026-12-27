# nonpareil-web

The browser application is **nonpareil-web**.

The browser app uses the same portable C core as the Windows and Android
apps. The core provides calculator firmware, KML skins, XML state files,
magnetic cards, the 82143A printer, modules, and the architecture-aware
debugger. Emscripten compiles the core to WebAssembly for the HTML and
JavaScript frontend.

## Install in a window of its own

Open the site over HTTPS or on localhost. In Chrome choose **Install**.
On an iPhone use Safari's **Share → Add to Home Screen** and turn on
**Open as Web App** if offered. The app still needs the site to load.
Web servers should send `.webmanifest` as `application/manifest+json`.

Chrome shares saved calculators between the installed app and the same site
in the same browser profile. The usual two-tab rule applies. Close the first
window before continuing in the other. An iPhone Home Screen app starts with
its own storage. Use **Save state as** in Safari, then **Open state** in the
app. Keep that file until you have checked your work. **On top**, where
available, opens a smaller window with the browser's own title bar.

## What is included

- All 39 prepared models from `tools/prepare_models.py` (Classic, Cricket,
  Woodstock, Spice, Topcat, Sting, Voyager and Coconut/Nut platforms),
  each opened through the frontend's own asset pipeline: the KML is
  fetched, parsed for its `image` references, and staged with the NCD
  and every skin PNG into Emscripten MEMFS before `npw_open` runs.
- Canvas rendering of the model's real skin: the C core renders the
  faceplate, LCD segments and annunciators exactly as the native
  frontends; the page only converts the RGBA words and blits them.
  Mouse/touch taps hit-test through the same KML button geometry, and
  host keyboard events go through the shared keyboard map
  ([keyboard-mapping.md](doc/native/keyboard-mapping.md)): Semantic or
  Alphabetic, chosen in the **Keyboard labels** panel, which also
  lists the current model's keys. Several keys can be held at once;
  right-click or a mouse drag off a key latches it, and on touch screens a
  half-second long-press latches it. On the HP-41C, CV and CX, only ON
  latches by touch while the calculator is on. Lift your finger to run
  a function or wait for NULL and lift to cancel.
- The page is one top bar and the calculator, centered and as large as the
  window allows. On the left you can fold the bar away, choose the model or
  overlay, or use **Appearance**, **Rotate** and **Firmware**.
  The right side has **Zoom**, the panel buttons,
  the theme (system, light or dark), **Keyboard labels**, **Reset**, the
  **Internal debugger**, **On top**, **Settings** and **Help**. A button that does not
  apply to the calculator is hidden. You can use the calculator while
  **Settings** is open. Panels open beside the calculator, several
  at once while it keeps room (the oldest close first), or below it in a narrow
  window. Drag a panel's left edge to set its width (arrow keys step it,
  double-click restores it); open panels and widths are remembered. **Reset** offers the power-on reset and
  **Factory Reset**, which clears continuous memory. Zoom defaults
  to **Fit**, using the largest scale that fits the available viewport width
  and height. Zoom offers 1/2×, 3/4× and half steps from 1× to at least 3×.
  Point at Zoom to see what 1× means for the current face.
  You can choose a size larger than the screen.
  The corner handle sets any scale, with its
  arrow keys in steps of 0.1×. The scale is remembered per viewer. Double-click the handle, or press Home on it, to return to Fit. Taps hit-test through the on-screen size. The
  printer paper fits the panel width (never scrolls sideways) and scrolls only
  when it is taller than the Printer panel.
  `python3 tools/test_web_layout.py` checks the layout and
  `python3 tools/test_web_topbar.py` the top bar.
- Calculator bookmarks use the model number, such as `#01`, `#19c`, or
  `#41cx`. The model picker updates the bookmark without adding a history
  entry or changing the query parameters. A bookmark selects the model and
  resumes that model's saved session and preferences. An unknown bookmark
  opens the HP-15C. A URL with no fragment opens the last model used in
  the browser, or the HP-15C on the first visit. Appearances and firmware
  variants share their model's bookmark.
- Every model opens with its adaptive skin by default. **Appearance** lists
  the faceplates, including any bitmap or user-loaded skins, and offers
  variants such as the HP-35 revisions and Voyager **DM Style**
  (10C, 11C, 12C, 15C, 16C). Choices are remembered per model. If a saved skin
  is unavailable, the adaptive skin opens with a notice. The release version
  appears in **Help > About**.
  "Load skin…" in **Appearance** loads an old Nonpareil skin
  (0.78, 0.79 or upstream `nui/`) for the calculator on screen: a ZIP or the
  KML with its images, chosen together. Images are found beside the KML, in a
  parent folder of the ZIP, or by name. The skin dresses the running calculator
  (its own ROM and state), is listed with the faceplates, and is kept in
  this browser (IndexedDB, up to 32 MB a skin) until "Remove skin"
  (`python3 tools/test_web_load_skin.py`). It is rendered by the core at the canvas's
  device-pixel size instead of being scaled by CSS. Dragging the corner handle
  keeps the proportions; with **Ctrl** held it stretches keys and gaps in either
  direction, while the legends keep their proportions.
  See [doc/native/adaptive-skins.md](doc/native/adaptive-skins.md);
  `python3 tools/test_web_adaptive.py` checks it.
- With the calculator focused, hold **Ctrl+Shift+Period** for 16× emulation speed.
- At any speed, the calculator runs at 1× while a key is held and during PSE. On the HP-41 it also runs at 1× while a catalog (CAT) shows its entries, during BEEP and TONE, and while HP-IL frames pass to real devices through a PIL-Box.
  Tab presses the calculator's first shift key.
- The browser tab shows the active calculator's icon. It shows an HP-35
  icon before a calculator opens. `python3 tools/test_web.py` checks the load, the switches and the fallback.
- **Program debugger** follows the calculator program pointer and supports Into, Over, Out, run to cursor and per-program breakpoints. Its controls and listing accept F2, F5–F9 and F11 while focused. Expand Stack and registers to inspect a stop.
- **Internal debugger** offers architecture-aware register and stack reports,
  raw memory view, bank-aware breakpoints (address, `bank#addr`, or
  HP-41 global labels), single-step, step-N, run-to-breakpoint,
  instruction tracing with CPU/clock/IR/octal/HP-IL options, and the
  four disassembly dialects (Nonpareil, HP, Jacobs/De Arras, ZENCODE)
  with per-architecture support flags.
- Save/restore: states download as the same `.nst` XML the native
  frontends write, and restore validates before committing, so a bad
  upload leaves the running calculator untouched. To go back, use **Open state**.
  It keeps the five backups most recently made or opened, plus any others
  made or opened within 24 hours of the latest. A state with
  an HP-41 module of your own needs the module's file: the page finds it by
  its SHA-256 among the files you gave it, or asks for it by name
  (`python3 tools/test_web_state_module.py`).
- Magnetic cards (HP-65 PROG text, HP-67/97 XML) with blank-card
  insertion, write protection and card export; on-screen printer paper
  for the HP-10/19C/91/92/95C/97 and HP-41 with the 82143A module. The
  Printer tab exports PNG and offers the MAN/TRACE/NORM switch when the
  82143A is present. `python3 tools/test_web_paper_export.py` verifies the
  export against the tape.
- Active library cards on HP-65/67/97 appear inside the skin above A–E,
  with white labels on black and the card name/ID above them. Eject restores
  the skin's default legends without removing the loaded program. The shared
  native fitter keeps text within each cell. The **Original card art** setting
  (Card library panel, default on, remembered in browser preferences) instead draws the
  card's original printed labels from its scan sidecars (`<card>.art.xml`,
  `.art.bmp`, `.art-anchors.xml`, fetched lazily for the loaded card only) when
  the native core verifies them and admits every region for this skin's band
  geometry; otherwise, and when switched off, the text labels are drawn.
- Card library: a card-reader model opens every bundled
  pac on its own, as Win32 and Android do, and a collection that fails is
  named while the others load. The selected card is shown under the list as its
  drawing when available. Clicking the card switches between drawing and text.
  The list shows only the cards this calculator reads (HP-65, or HP-67/97)
  until **All models** is ticked, and follows a model change. The active card
  band is laid out again at device pixels on a canvas over the faceplate, the
  way the printer paper is, so the original scans are admitted and drawn at the
  size they are seen. The faceplate bitmap band underneath is unchanged.
  `python3 tools/test_web_card_library_014.py` checks it.
- The HP-41C/CV/CX, the Voyagers (10C, 11C, 12C, 15C and 16C), and the
  HP-35/65/67 have a **Back label** button in the top bar. It shows the same
  vector artwork as Windows and Android while the calculator stays open.
  See `doc/native/back-labels-sources.txt` for the artwork sources. Drag the lower-right handle
  to set the preferred size for that model. The panel grows with the label.
  Labels with portrait and landscape layouts can be resized freely and choose
  the layout that best fits the new shape. Fixed layouts keep their proportions.
  Home on the handle restores the fitted size. The core redraws the vector artwork at device resolution when the window
  changes size.
  `python3 tools/test_web_back_faceplate.py` and
  `python3 tools/test_web_tabs.py` check it.
- Load a listing in **Programs** with **Import…**, then **Apply**. Use
  **Edit as Text** to add steps to an existing listing before applying.
  [Program memory guide](doc/native/program-memory.md)
- Adaptive skins: one adaptive skin per model, portrait
  when the canvas is taller than square and landscape when wider; the
  emulator switches faces as the canvas changes shape. **Lock orientation**
  keeps the model's standard orientation instead
  (remembered per model as `nonpareil.orientationLock.<id>`). The **Rotate**
  button in the top bar turns the calculator to its other orientation: a
  Default face turns in place at the same size; a bitmap skin switches to its
  paired portrait or landscape skin. A faceplate with one orientation shows no
  button, and Lock orientation grays it. In **Appearance**, check **Compact**
  to hide the case, nameplate and margins.
  At a fixed zoom the keys keep their size. Fit scales the face again.
  The page remembers your choice for each model as `nonpareil.compact.<id>`.
  It hides the checkbox on faces without a compact view, including Photo
  and Classic. `python3 tools/test_web_rotate_compact.py` checks both.
- **Magnify display**, also in Appearance, grows the digits inside the same
  display window, as View > Magnify Display in Nonpareil+ (not on the HP-75C;
  remembered per model and orientation as `nonpareil.magnify.<id>.L` or `.P`).
  `python3 tools/test_web_magnify.py` checks it.
- Copy display: the "Copy display as text" and "Copy display as
  image" buttons at the foot of the **Stack and registers** panel, and Ctrl+Shift+C (text; Chrome and
  Firefox may keep it for their developer tools) and Ctrl+Alt+C (image, the
  display's rectangle as a PNG). `python3 tools/test_web_copy_display.py`
  checks it. **Ctrl+C** copies the display as a value and **Ctrl+V** pastes a
  number into X, or one line in EDIT mode on the HP-75C (Cmd on a Mac), without a question by the browser; selected
  text, text fields and open dialogs keep the browser's own copy and paste.
  `lite/clipboard_replay.py` checks both, on this page and in Nonpareil-Lite.
- Program library: under it, HP's application books for the
  current calculator, book then program, with the book, part number,
  edition, example page, credit, source and any correction note. Load asks
  the CLEAR PRGM question and keys the listing in. If a program exceeds the
  calculator’s available memory, the library shows what it needs. On an HP-41
  it can suggest a SIZE setting to free memory. Loading is blocked until
  enough memory is available. With **Show programs for
  all models**, the library translates compatible keystroke listings using its
  [command cross-reference](doc/native/program-command-cross-reference.md).
  The page
  fetches `programs/library.xml` once and each listing only when it is loaded;
  serve the `programs` directory beside `index.html` (a local build needs
  `build/wasm/programs -> ../programs`, as for `cards`).
  `python3 tools/test_web_program_library_page.py` checks it.
- Pressing a calculator key while the emulator is paused shows a short notice
  over the faceplate. In the **Debugger** tab, Trace is at the top and the
  raw memory and HP-41 memory tools are at the bottom. The text mirror under
  the faceplate reads blank HP-10 digits as spaces and the Voyager running
  message as "running".
- HP-41 extras: module loading/removal (every module `prepare_models.py`
  bundles in `modules/`, listed in `models.json` "modules" and
  offered in that order: HP's modules first, named "HP 82143A Printer", then
  the third-party ones by name; plus arbitrary uploads), RAW import, export
  and Export All in the Programs tab's Program memory, DM41 dump
  import/export and V41 LOD import/export — all through the same core code paths as the
  native frontends.
- **Wand.** On an HP-41, open **Modules**, select **HP 82153A Barcode Wand**
  and a free port, then click **Plug in**. Click the **Wand...** pen button.
  All sections start closed. **My programs** (CAT 1) follows the global labels
  in memory. **Module functions** (CAT 2) and **Functions** (CAT 3) come next.
  **Characters** marks printer symbols that look different on the display.
  Click a key, program, function or constant once to scan it. A confirmation
  appears briefly above the search box. Errors stay until your next action.
  Search matches each line. Type at least three characters to include group
  names, module names and alternate spellings. You can also scan your entry
  as **Number**, **ALPHA text** or **Append to ALPHA**.
  Clearing the field restores your place in the list. See the
  [Wand guide](doc/native/v41-card-wand.md) for examples.
- HP-41 module changes keep memory (`doc/native/hp41-module-memory.md`).
  Use **Plug in** or **Upload module…** for the chosen port. Use **Unplug**,
  **Move up** or **Move down** on an installed module. Each change goes through the shared port rules
  and is made with the calculator off, as on a real HP-41. A replace, remove
  or move asks first and says, in the core's words, what it loses (or
  "Nothing in memory is lost."); a plug into an empty port asks only when
  something is lost. The four ports and the active-bank page report update
  at the foot of **Stack and registers**. After **Open state** or a V41 import, the page
  shows the core's notice when a file's modules had to be re-placed or left
  out (`tools/test_web_module_memory.py`).
- On models with sound, **Settings → Play calculator beeps** is on by default.
  Click, tap or press a key to let the browser start audio. HP-41 beeps
  and HP-01 alarms use the same square-wave renderer (`np_audio_render`)
  as the desktop and Android apps. The page uses an AudioWorklet when
  available and falls back to a ScriptProcessorNode.

The model-agnostic bridge (`native/web.c`) exposes card, printer and module
capabilities. HP-01 includes its production Cricket watch firmware; HP-10 uses
Nixon's replacement firmware. See each model's provenance documentation for
other supplied or extended ROM variants.

## Runtime pairing checksums

Ordinary CMake WASM builds create `SHA256SUMS` beside `nonpareil_js.js`
and `nonpareil_js.wasm`. It contains exactly these two basenames in the standard
`sha256sum` format (lowercase digest, two spaces, filename, newline). The linker
post-build step runs after both outputs are complete; the default `web_frontend`
target also refreshes the manifest after copying the frontend, including when a
manifest was deleted without changing the binary. Building only `nonpareil_js`
refreshes it when that target relinks; use the default build or `web_frontend`
to recover a deleted manifest without relinking.

The helper publishes a complete manifest by rename. Missing or empty runtime
files fail the build and remove stale checksum files. Do not serve a directory
while it is being rebuilt. For a deployment use the complete archive from
`tools/package_web.py`. Its `SHA256SUMS` covers every file except itself.

In the archive each script, stylesheet, font, icon, calculator and face file
has the first 16 digits of its SHA-256 sum in its name. The page names its
own list of these files, `assets-<sum>.txt`, and verifies it before loading
the runtime. An older page can load its own files or ask for a reload.
Keep the names intact when installing the site. Cards, programs and modules
keep their published paths and are checked against the same list.
The browser fetches `models.json`, overlays and optional faceplate pacs again
so you can still edit them or run `serve.py --index-pacs`.

`python3 tests/test_web_checksums.py` (host CTest `web-build-checksums`) exercises
the production CMake hooks with a small host-compiled fixture: clean builds,
explicit target builds, changes to both outputs, missing-manifest recovery,
paths containing spaces, and missing/empty output rejection. It does not execute
WebAssembly or test browser loading.

## Try it

```sh
# 1. Host tools and model assets (once, and after ROM/KML changes):
cmake -S . -B build/native -G Ninja
cmake --build build/native

# 2. WebAssembly build (Emscripten SDK, see below):
source ~/opt/np-emsdk/emsdk_env.sh
emcmake cmake -S . -B build/wasm -G Ninja -DNP_FETCH_XML=ON -DNP_SMALL_BUILD=ON
cmake --build build/wasm

# 3. Serve the compiled frontend and the linked build/runtime assets:
python3 build/wasm/serve.py
# then visit http://127.0.0.1:8765/
```

The packaged `serve.py` scans `faceplate-pacs/*/manifest.xml` on each catalog
request. Extract a pac beside `index.html` and reload. Open `?debug=pacs` to list discovered pacs in About.
Classic and Photo also work on a plain static host. A pac packaged in the web
ZIP (`tools/package_web.py --pac`) is already listed in its `models.json`, so
static hosts offer it too. The Classic pac is never packaged in the web ZIP:
its photographs by David Hicks are released only in that pac. For other pacs on static hosts, run
`python3 serve.py --index-pacs` after adding or removing a pac, then upload
the updated `models.json` and pac files. The source tree documents the pac format in `FACEPLATE-PACS.md`.

On a fresh calculator press **ON**, then **←/CLx** to dismiss the
memory-lost indication, and try **2 ENTER 3 +** (the 11C/15C/41C show
`5.0000`, the 12C `5.00`, the 16C hexadecimal `5`).

The SDK lives at `~/opt/np-emsdk` (doc/native/build-toolchains.md); another path may be used by adjusting
the environment command above. The pinned version is
Emscripten 7.0.0, commit `777e6e5db7b4990bcaeb1b9998ed642cc84e6629`,
SDK release `sdk-releases-6afbd83493d647051772d491124187d4e9a0cda9-64bit`.
Reinstall with:

```sh
mkdir -p ~/opt && git clone https://github.com/emscripten-core/emsdk.git ~/opt/np-emsdk
cd ~/opt/np-emsdk
./emsdk install 7.0.0
./emsdk activate 7.0.0
```

`NP_FETCH_XML=ON` builds the pinned libxml2 2.12.10 for WASM exactly as
the cross builds do; no host libraries leak into the module.

## Browser test suite

`tools/test_web.py` loads the real page under Playwright Chromium,
opens **all 39 models** and runs arithmetic on every one using the prepared
firmware supplied by the model preparation pipeline (including production
HP-01 and Nixon replacement HP-10 firmware). It also exercises state round trips (including the real file
picker), breakpoints, stepping, dialects, cards, the 82143A module with
trace printing, BEEP dispatch, DOM-level mouse/keyboard input, and
transactional model switching with failure preservation. Button click
targets are computed from each skin's real key geometry (KML `size`
clauses or PNG IHDR dimensions).

```sh
python3 tools/test_web.py           # full suite, all 39 models
python3 tools/test_web.py --quick   # representative subset
python3 tools/test_web.py --url http://127.0.0.1:8765
```

Requirements: Python 3, `playwright` (pip) and a Playwright Chromium in
`~/.cache/ms-playwright`; without `--url` the script serves
`build/wasm` itself on an ephemeral port.

All the browser scripts (`tools/test_web*.py`) run, each on its own port and with
its own output folder, through one runner:

```sh
python3 tools/run_web_tests.py --tier quick   # the sound, fast scripts (tools/check.sh --web)
python3 tools/run_web_tests.py                # every script
python3 tools/run_web_tests.py --only test_web_input --jobs 3 --slot /path/to/slot
python3 tools/run_web_tests.py --list         # what runs, and the arguments it gets
```

The scripts need the whole of "Try it" first: step 1 builds the host tools and
prepares `models.json`, the calculators, cards and programs, and a wasm build made
without them hangs on its first page. `test_web_adaptive_card_band.py` and
`test_web_adaptive_faces.py` also need `np-face-test` from the small build
(`cmake -S . -B build/native-small -G Ninja -DNP_SMALL_BUILD=ON -DCMAKE_BUILD_TYPE=MinSizeRel`, then
`cmake --build build/native-small --target np-face-test`). The runner stops with
that message when a product is missing. Two scripts compare two builds
(`test_web_cache_busting.py`, `test_web_rc_upgrade.py`), and two need the
`upstream` git remote (the original Nonpareil repository); the runner names them
at its start as not in this run (RELEASING.md says when to start them). A script that
leaves a part out, such as Firefox where it is not installed, is `SKIP`; the run then
ends with `NOT COMPLETE` and exit status 77.

`test_web_faceplate_pac.py` and `test_web_photo_faceplates.py` test a release's finished
web ZIP with the Classic and the Photo pac. They run when `dist/` holds those ZIPs of
this version. `python3 tools/run_web_tests.py --packages DIR` runs only these two, on the ZIPs in
DIR; it needs no build, and a missing ZIP is a failure.

Note for debugger users: idle Voyager models park their Nut CPU in a
wait state — single-stepping cannot advance a sleeping CPU until a
timer or key event wakes it. Step tests use the 41C family, matching
the native trace suite.

`python3 tools/test_web_input.py --url http://127.0.0.1:8765` additionally
checks real browser keyboard/touch ownership, HP-41 rollover and focus loss,
Voyager arithmetic, HP-01 watch/arithmetic/alarm behavior, and exactly 2.5 seconds
of finite digital alarm samples followed by silence. It opens its own browser
context; it does not claim physical keyboard, touch hardware or audible output
validation.

Recorded validation for this revision: the full 39-model browser suite passed
146 checks; the separate input/watch suite passed 26 checks, including toolbar
Enter/Space activation without calculator key injection. Alarm audio was checked
as digital samples, not through physical speakers.

`python3 tools/test_web_preferences.py --url http://127.0.0.1:8765` verifies
startup, skin/model changes and arithmetic with storage reads denied and writes
throwing quota errors. This focused fault-injection suite passed 18 checks.

## Design notes

- **Single calculator, transactional swaps.** The page owns one
  simulator. `npw_open` fully opens the candidate first and closes the
  previous calculator only on success; the frontend stages all assets
  before calling it, so a failed load (bad KML, missing ROM, 404)
  leaves the running calculator untouched. Async operations carry a
  model-generation token so a stale upload or fetch can never apply to
  a newer model, and the requestAnimationFrame chain is retired by the
  same token on every switch.
- **Input ownership.** HP-41 key releases affect only their physical keyboard
  code or active pointer. Two inputs mapped to one calculator key share ownership.
  Blur/hidden events release all input; Voyager retains its legacy single-key
  debounce. Browser pointer IDs map to bounded native slots.
- **Per-model state continuity.** Switching models saves the outgoing
  calculator's state to MEMFS and restores it when the model returns
  (a failed save or restore keeps the current calculator unchanged).
  Each model's session is also kept in the browser's storage: about a second
  after the last key, click or change, when the display has settled after a
  program, and when the page is hidden or closed. A reload or a browser crash
  brings it back. With the same model open in two tabs, the first to save keeps
  the session; the other says so and saves nothing over it.
  A stored session that cannot be opened is left alone until
  the user answers Replace or chooses Factory reset. Download states or LOD
  bundles for copies that outlive the browser's storage. Model/skin
  preferences are best-effort: denied storage or exhausted quota does not
  interrupt calculator operation, but preferences may not persist.
- **Files are MEMFS paths.** The bridge keeps the native path-based
  API; the frontend stages uploads with `FS.writeFile` and downloads
  results with `FS.readFile`. Uploads are size-limited per artifact
  type. Imported modules and LOD sidecars remain in unique session directories
  so returning to saved models can restore their dependencies. Retained uploads
  have a 256 MiB session budget; failed imports are removed.
- **No framework, no build step for the frontend.** `web/` is copied
  verbatim beside the WASM output; the only generated artifacts are
  `nonpareil_js.js`/`.wasm`.

## Licensing

The code from Nonpareil is GPL version 3 and the new code of Nonpareil+ is
GPL version 2 or later (see `LICENSING.md`, `COPYING`, `CREDITS`, `LICENSES`).
`native/web.c`, `web/` and `tools/test_web.py` are new files of Nonpareil+
(SPDX headers in each file). ROM images remain the property of their
owners and are served from the locally prepared tree, not embedded.

## Remaining work

- HP-IL/IR network transports (UDP/serial transports are
  compiled out of the WASM core).
- Audible playback verification on real hardware (the tone path is
  covered digitally by the browser test).
