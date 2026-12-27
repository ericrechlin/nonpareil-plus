# Nonpareil-Lite

Open `index.html` from disk and choose a calculator, or open its HTML file directly.
Each file contains the calculator’s stock firmware, Default face, and the
shared simulator and face renderer compiled to WebAssembly. All 37 included
stock calculators work offline with a mouse, touch, or keyboard.
Settings can save and open Nonpareil+ state files, and the browser remembers
each file’s session. In a test, Firefox on Windows and Chrome on Android opened
the local files and kept their sessions; Firefox on Android could not open
local HTML files.

Use the triangle to collapse or restore the header. Settings holds Compact
mode, emulation speed, keyboard mapping, and model-specific controls.
Programs and Stack and Registers open from the header. On supported models,
the Program Library in Programs loads examples from the published books.
The HP-95C offers programs A–D in its Programs panel. Printing models show
their paper on the calculator.

On the HP-65, HP-67 and HP-97, open **Cards** in the header to browse the
model’s card pacs, show the drawings above A–E or load the cards. Switch to
RUN to load or import a card and to W/PRGM to record a new one. Reading a
blank card in RUN can erase program steps. Cancel the warning to keep them. The Card
Library also edits labels and exports cards. The HP-65 uses `.prog` files,
and the HP-67 and HP-97 use XML.

The HP-41C, HP-41CV and HP-41CX include HP application pacs and selected
third-party modules. The Wand tool is available in the desktop, web and
Android apps only.
Choose a port and a module in **Modules** in the header. Lite offers to plug in dependencies
such as Library 4 when there is room. Saved states using the bundled versions
open in either Lite or Nonpareil+. An uploaded module travels with the browser
session. Keep the original .MOD to open an exported state elsewhere.

The HP-75C opens **Files and Ports** from its header. This pane imports and
exports calculator files, mounts LIF volumes, and offers DOSLINK, the HP-75
Program Library, and the bundled ROM and memory options. The stock Capricorn
ROMs are packaged as separate binary assets inside the HTML file.

## Lite release notes

- In 1.1, Open State offers to save your current calculator first.
- If your saved calculator cannot be read, try Reload. If it becomes readable after Start New, choose Open It to continue, or Save It as a File to download it before you start a new calculator. A calculator set aside this way opens again with Settings, Open Set-Aside Calculator; the one you have then takes its place.
- Ctrl+C copies the display as a value. Ctrl+V pastes a number, or one line in EDIT mode on the HP-75C. Use Command on a Mac.

## Build

Build the host `uasm` and `build_ncd` tools, then build the opt-in Emscripten
target `np_lite_wasm` and run the Python packer. Follow the commands in the
[Lite build instructions](../lite/README.md). The Lite CTest checks exercise
three models in headless Chromium by default.
The release test covers every included model.

## Add a model

1. Add its model ID, display name and supported features to `MODELS` in
   `lite/pack.py`. The shared generators supply the stock definition and the first face in its Default
   KML. Confirm that orientation and the licenses of its assets and fonts.
2. Confirm that the definition’s firmware words survive packing and
   reconstruction. Review which settings and controls the model needs.
   Surface any new features through the shared core and the Lite bridge.
3. Extend the browser replay with the model’s power-on and arithmetic key
   sequence. Compare the results and state exchange with the main Web app,
   then check the face and touch input in the offline file.

[Licensing](../LICENSING.md)
