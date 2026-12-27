# Nonpareil-Lite

Open `index.html` from disk to choose a calculator or variant. Each linked
file, such as `11c.html`, contains the calculator’s firmware and face.
`15cce.html` runs 15.2 firmware, and `16cce.html` runs Extended Memory firmware.
Both show the Collector’s Edition lettering.
For the HP-80, `80.html` runs the patent version and opens saved calculators
from 1.0. Use `80regular.html` for Teenix's regular version. Each page
keeps its own calculator.
The calculator, simulator and assets work offline. Use the mouse, touch,
or your keyboard. Escape returns keyboard focus from the face to the header
or its restore button. On the HP-75C, Escape is ATTN and Shift+Escape
returns focus to the header.

In browsers with Document Picture-in-Picture, choose **On top** to keep the
calculator above other windows. Click the small window to type. Resize it
by dragging an edge. Close it or choose **Return calculator to this tab**
in the original tab to bring the same calculator back. Keep the tab open
while you work. Closing it closes both windows.

The header opens Stack, Programs, Cards, Modules and Back label sidebars where
available. Wide windows fit two sidebars. Opening another closes the oldest one.
On phones, sidebars open over the calculator, and showing or loading a card
closes the Cards sidebar. The theme
button cycles through Auto, Light and Dark. Auto follows your system theme.
Programs accepts pasted listings for the current calculator and can save them
as files for Nonpareil+. **Revert** reloads the calculator’s listing. On
the HP-41 series, **Delete** removes the selected program after confirmation.
On models with books, open **Program library** in the Programs sidebar, choose
a book and a program, then select **Load**. The HP-41 adds the listing to the
programs already in memory. Keyboard listings follow the calculator’s normal
program entry rules. Book links appear next to the catalog credit.

**Ctrl+C** copies the display as a value, and **Ctrl+V** pastes a number into X,
on the HP-75C one line in EDIT mode (Cmd on a Mac). Selected text, text fields
and open dialogs keep the browser’s own copy and paste.

Settings includes Compact mode where the face supports it, Magnify display
(except on the HP-75C), **Speed**, **Save state as** and **Open state**.
The normal speed reads **1× real time**. On models with sound you can turn
**Play calculator beeps** on or off. On the HP-65, HP-67 and HP-97, open **Cards**
to show, label and load cards. Import in RUN or choose New Card in W/PRGM,
then Export to download the card. The HP-65 uses `.prog` and the HP-67 and
HP-97 use XML. Click or tap printed paper to tear it off after confirmation.
**Page Down** advances the paper on the HP-91, HP-92, HP-95C and HP-97.
Paper rolls and cards are retained in the browser session.
The HP-41C also offers the single and Quad Memory Modules.
The HP-41 series offers built-in application pacs and other ROMs through
**Modules**, which also accepts .MOD files. Keep the corresponding .MOD file for any exported state that uses
an uploaded module. If local storage is available, your browser keeps your
session when you use the same file path and browser profile. To keep a copy, use
**Settings → Save state as**. Use **Settings → Open state** to read it.
Now and then Chrome shows a page opened from a file an empty Local Storage. The
page then loads itself again once, and if that does not help, it asks. Try Reload
first. If the calculator becomes readable after Start New, choose Open It to go on
with it, or Save It as a File to download it before you start a new one.

## HP-75C

**Files and Ports** imports numbered BASIC listings, raw HP-75 files such as
programs, text and LEX, and files selected from LIF disc or cassette images.
Choose a file in calculator memory and use **Export .75** to download it in
the same raw format. **Program library** has the eleven Users’ Library
Solutions books and HP’s HPILCMDS, MCOPY and INSTALL LEX files.

**HDRIVE** mounts or creates LIF images. The browser keeps the mounted copies.
Download an image to take its changes back to a folder on the host. Use
**ASSIGN IO** on the calculator and give HDRIVE1, HDRIVE2 and DOSLINK
two-character names. With `ASSIGN IO ':D1,:D2,:DL'` you can use
`CAT ':D1'` and `COPY 'PROG' TO 'PROG:D1'` with a mounted volume.
**DOSLINK** takes an input file and downloads raw output. With the built-in
I/O ROM in a port, `ENTER ':DL' ; A$` reads input. Set `PRINTER IS ':DL'`
to send the output of `PRINT` to the download. **Reset pointers** lets
DOSLINK read from the start again.

The ROM and memory controls include the optional 8 KB RAM module and the
Expansion Pod’s electronic disc (`:XMEM`). Lite uses the Default LCD face.
Nonpareil+ also offers the Large Screen and Photo faces, keyboard overlays,
external HP-IL connections and printer, custom HP-75 ROM images, debugger
tools, and its platform-specific input and clock options. Both can use
LIF cassette images. The HP-75C’s physical magnetic-card reader is outside
the native emulation. The browser remembers mounted media separately from
the calculator state. To move to another path or browser, download the media
you need as well as the state.

## Build and test

Use the project's Emscripten, CMake, Ninja and model-generation tools. Run
compiles through the build slot launcher when using the shared build machine.
With Emscripten active, run these from the repository root.

```sh
cmake -S . -B build/lite-host -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build/lite-host --parallel "${HPSLOT_J:-2}" --target uasm build_ncd
emcmake cmake -S . -B build/lite -G Ninja -DNP_FETCH_XML=ON -DNP_SMALL_BUILD=ON \
  -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_PROJECT_INCLUDE="$PWD/lite/targets.cmake" \
  -DNP_LITE_HOST_TOOLS="$PWD/build/lite-host" -DPython3_EXECUTABLE="$(command -v python3)"
cmake --build build/lite --parallel "${HPSLOT_J:-2}" --target np_lite_wasm web_frontend
nice -n 10 ctest --test-dir build/lite -R '^lite-' --output-on-failure
```

Use a Python interpreter with the project’s model-generation dependencies and Playwright installed.
The CTest cases generate and replay the HP-35, HP-15C and HP-97 in
`build/lite/lite-review` using headless Chromium and Playwright for Python.
Configure with `-DNP_LITE_RELEASE_TEST=ON` to pack and replay every model. The comparison
serves the main Web app on loopback and opens Lite from disk with the browser
offline. The checks leave a JSON record and desktop and phone screenshots
alongside the HTML files.

To generate the standalone HTML files and index, run the packer directly.

```sh
python3 lite/pack.py --tools build/lite-host --engines build/lite --output build/lite-files
```

For a shared index, give the builder both directories of calculator HTML files.
It checks for duplicate calculator filenames before copying and replaces the two
source indexes with a shared one in the destination. It verifies that each
copied calculator matches its source byte for byte.

```sh
python3 lite/combined_index.py --nonpareil build/lite-files --emu-web /path/to/emu-web-files --output build/combined
python3 lite/combined_replay.py build/combined
```

Pass `--terser /path/to/terser --csso /path/to/csso` to minify the page
scripts and stylesheets for release.

Each page has a size limit in `lite/size_limits.json`, checked by the
`lite-sizes` test, which `tools/check.sh` runs on every page. If a page is meant to grow, pack all the calculators without
minifiers and record new limits:

```sh
python3 lite/check_sizes.py --files build/lite-files --update
```

The 15C and 15C Collector's Edition data limits went up by 4,000 bytes when
program listings learned more spellings of the key symbols, spelled-out tests
and column headings. That code is part of the engine and adds 833 bytes to each
page.

The 10C, 11C, 12C and 16C data limits went up by 4,000 bytes when the Stack and
Registers list learned to show only what is real for each calculator, and the angle
mode of the LED calculators. That code is in `native/user_registers.c`, which every
engine links, and with a small face change adds 698 bytes to each of these pages (their
calculators have no angle row to show).

[The model guide](../doc/nonpareil-lite.md) explains how to extend the build.

The repository's licensing file explains the licenses of the combined
simulator and its model assets. Each HTML file carries the notices for its
contents in About.
