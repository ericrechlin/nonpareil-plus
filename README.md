# Nonpareil+

Nonpareil+ runs vintage Hewlett-Packard calculator firmware in a shared C
simulator with Windows, Linux and macOS (Qt), Android, and WebAssembly frontends. In addition to the
calculator, the frontends offer a program library, magnetic cards, printing,
HP-41 modules and debugging tools where the selected model supports them.

[Nonpareil-Lite](doc/nonpareil-lite.md) runs 37 models offline as standalone HTML files.
Open its index from disk to choose a calculator. In a test, Firefox on Windows and
Chrome on Android opened the local files and kept their sessions; Firefox on Android
could not open the local HTML file.

## Supported models

| Family | Models |
| --- | --- |
| Calculator watch | HP-01 |
| Printing desktops | HP-91, HP-92, HP-95C, HP-97 |
| Compact printing calculator | HP-10 |
| Classic | HP-35, HP-45, HP-55, HP-65, HP-70, HP-80 |
| Woodstock and related models | HP-19C, HP-21, HP-22, HP-25, HP-25C, HP-27, HP-29C, HP-67 |
| Spice | HP-31E, HP-32E, HP-33C, HP-33E, HP-34C, HP-37E, HP-38C, HP-38E |
| HP-41 | HP-41C, HP-41CV, HP-41CX |
| Voyager | HP-10C, HP-11C, HP-12C, HP-15C, HP-16C |
| Handheld computer | HP-75C |

The firmware menu offers early HP-35 and HP-45 versions, HP-12C Improved,
HP-15C CE and CE 15.2, and HP-16C Extended Memory and 16C+. The HP-10 uses
Tony Nixon's replacement firmware. The HP-95C uses reconstructed firmware.

The HP-21, HP-22, HP-25, HP-25C, HP-27 and HP-29C, and the Spice series
HP-31E, HP-32E, HP-33E, HP-33C, HP-34C, HP-37E, HP-38E and HP-38C, also offer
Bernhard Emese's Panamatik LP firmware. Choose **Panamatik LP** in the firmware
menu (the original firmware stays the default). Nonpareil+ runs his unmodified
LP board firmware (`third_party/panamatik/`: the Woodstock board's for the
Woodstocks, the separate Spice Low Power board's for the Spice calculators) on an
emulated PIC16F1519 with the board's flash, clock, keyboard, LED display and
buzzer, so the calculator shows his logo, ticker text, date and time, program
library and calculator menu. Hold **1** for three seconds to open that menu,
from any calculator the board runs; **+** and **−** step through it, **ENTER**
starts the calculator shown and **CLx** leaves it.
The calculator you pick runs on the face you have open, as on the real board,
and the board keeps each calculator's memory; Nonpareil+ never changes the face
or firmware by itself. The Woodstock board's menu also has the Spice
calculators and the HP-67E, HP-35E, HP-45E, HP-55E, HP-70E and HP-80E, which run
on the Woodstock calculator you have open, with its keyboard and display. On a
default face, the keys show the legends and colors of the calculator you picked,
and its name ("Panamatik HP-27E LP") appears under the keys; the HP-67E shows the
HP-67's keys one row down with A to E above the top row, and the HP-35E to HP-80E
show their name only. **Show Panamatik calculator's keys** turns that off. As on
the real board, **Edit > Reset** starts the calculator the board last went to
sleep in, and **Factory Reset** the face's own. The clock shows your computer's local time. On
Android the voltage and temperature displays show the battery's; elsewhere they
show 3.01 V and 20 °C. **Disable sleep mode** (File > Firmware on Windows, View >
Settings on Android, the toolbar on the web) keeps a Panamatik
calculator on until you turn it off. See
[third_party/panamatik/README.md](third_party/panamatik/README.md).

The HP-75C is ported from J-F Garnier's Emu75. What you type on the PC
keyboard goes to it as text, and PC keys stand for its other keys (F1 to F12,
the arrows, Shift and Ctrl held for SHIFT and CTL, Caps Lock for its LOCK).
Its clock is set from the computer's at a cold start. **View → Variant →
Large Screen** adds an HP-IL video interface whose 80-column screen fills the
display, as in Emu71+. Emu75's HP-IL drive, printer and DOSLINK are on its
loop, and HP-75 Modules holds the Math and I/O ROMs, other ROM images, the
8 KB memory module and the Expansion Pod. Its Program Library has the
Users' Library Solutions books Math I, Math II, Math III, Statistics, Test
Statistics, Electronics, Finance, Real Estate, Games I, Games II and Graphics:
loading a program types it in as a BASIC file. See [doc/native/hp75.md](doc/native/hp75.md).

## Run a package

- **Windows**. Extract the entire `*-win64.zip` for x64 or `*-win32.zip` for x86
  and run `nonpareil.exe`. Keep the extracted directories beside the executable.
- **Linux**. On Ubuntu 24.04, Debian 13 or newer, install the `.deb` with
  `sudo apt install ./nonpareil-plus_<version>_amd64.deb`, then run `nonpareil-plus`
  (or pick Nonpareil+ in the application menu). Or run the one-file `*.AppImage`:
  `chmod +x` it and start it; nothing is installed. It uses Qt 6 (see `Qt-notice.txt`).
- **macOS**. There is no download: you build the program yourself, as described in
  [Build the macOS version](#build-the-macos-version). It is not signed by an Apple
  developer and has not been tested by this project.
- **Android 8.0 or later**. Install `nonpareil-plus-<version>.apk` on an ARM64 or x86-64
  device and open Nonpareil+. The APK includes the models, cards and programs.
  Install a new version over the old one: calculators, programs, settings and faceplate
  packages all stay.
  From a development machine with USB debugging enabled, you can install it
  with `adb install path/to/nonpareil-plus-<version>.apk`.
- **Web**. Extract the entire `*-web.zip` and serve that directory over HTTP.
  Run `python3 serve.py` there, then
  open `http://127.0.0.1:8765/`. Use a browser with WebAssembly support.
  The archive includes `SHA256SUMS` for checking the extracted files. See
  [browser controls and storage](README-web.md) for more.
- **Source**. Extract `*-source.zip` for the source, build instructions and
  asset provenance. Run the build commands below from the extracted `nonpareil-plus/` directory.

On Windows, **1×** puts 600 pixels on the calculator's long edge at 100%
display scaling, and more at higher scaling: 900 at 150%. The HP-01 watch is
half that, 300. **View → Zoom** offers 0.5×, 0.75× and 1×, then every 0.5× up
to the largest size that fits the monitor (5.5× for a Voyager on a 4K monitor
at 100%), and always up to 3×, graying any size whose window would not fit the
screen. The web's zoom menu does the same for the screen it is on. **Zoom In** (Ctrl+=) and **Zoom
Out** (Ctrl+-) at the top of that menu go to the next size up or down, from
any size. A calculator opens at the largest size
of at least 1× that keeps it no taller than half the screen: 1.8× on a 4K
screen at 100%. Where 1× is already taller than that, it opens at 1×, or at the
largest size that fits if 1× does not. **Default Zoom** (Ctrl+0) returns to that
size. A size you choose or drag to is remembered for that model and face. On
the Photo and Classic faceplates, 1× is the photograph's own pixels. With the
title and menu bars hidden, dragging an edge snaps those faceplates to 0.5× and
to 1×, 1.5×, 2× and so on; the other faces take any size.

**Compact mode** shows a Default face without its case: just the display, the
switches, the keys and their legends (and a printing calculator's paper),
cropped to the innermost panel around them. The case and its plastic border,
the band above a Voyager's display, the rails or ring around the keyboard,
the wordmark and the margins are left out, with the same margin left and
right. A printing desktop keeps the lower half of its paper, where new lines
appear, and a portrait Woodstock keeps room under its keys for a Panamatik
board's name. It is off at first and remembered for each model.
On Windows it is **View → Compact Mode**, on Android **View → Preferences →
Compact mode**, and on the web the **Compact mode** checkbox after the skin
menu and Rotate. On Windows the keys keep their size and the window shrinks
around them, and the zoom sizes keep meaning the same key size. On the HP-01
watch it shows the crystal alone, without the band or the case. The Photo
and Classic faceplates have no compact view, so the setting is grayed out
there.

**Show Keyboard Mappings** prints on each key of a Default face the computer
key that presses it, in a box like a key of a computer keyboard: [Tab], [Esc],
[A], [7], or two side by side where two keys press it ([A] [Q]). The key's
own legends stay, faded, under the box. The names come from the map the
keyboard itself uses, so they follow the Semantic or Alphabetic map and a
keyboard overlay's own keys. It is off at first and remembered for each model.
On Windows it is **Help → Show Keyboard Mappings**, on Android **Help → Show
keyboard mappings** (for a hardware keyboard), and on the web the **Show
keyboard mappings on the keys** checkbox in the Keyboard tab. The other
faceplates and bitmap skins don't have it, so the setting is grayed out there.

Use the Card Library for HP-65 and HP-67/97 magnetic cards. **Show card**
(**Show selected card** on the web, **Show** beside **Load card** on Android)
puts the selected card above A–E without reading it. Memory is unchanged, and
the card stays in the window while you load others from the same program. Loading a card
from another program or choosing Remove Card takes it away. Use the
Program Library for loadable program listings, or the HP-41 Modules menu for
HP-41 application pacs; its **Browse Modules…** opens the HP-41
Modules Browser, which describes every bundled module. The keyboard overlays under **View → Overlay**, for
the HP-41 and the HP-15C, are files in the `overlays` folder beside
`nonpareil.exe` or `index.html`: edit one, or add your own and list it in
`overlays/overlays.xml`. [overlays/README.md](nui/overlays/README.md)
describes the format (the folder is `nui/overlays` in the source).

An HP-41 with the HP-IL module can talk to the Virtual HP-IL programs for
Windows, such as ILVideo (a video interface) and ILDoslink (file transfer),
through **Tools → Virtual HP-IL**. The
[Virtual HP-IL primer](doc/native/hpil-devices.md) shows how to set the ports
of each program so that they form a loop.

#### HP-65 program cards

An HP-65 card is a plain text file of keycodes, the "PROG" format of Greg
Sydney-Smith's HP-65 emulator. **Save Returned Card** writes it as a `.prog`
file, the same format the bundled card libraries use:

```
PROG 3
001: 23
002: 34 01
003: 24
```

- The first line gives the number of steps (0 to 100).
- Then each step is on its own line as the HP-65 keycode: one code for one key, or two for a prefixed key
  (`34 01` is RCL 1). The step numbers (`001:`) are optional.
- Text after the last step is ignored by the card reader: the `CARD` and `HELP` sections of archived cards,
  the lettering (title and key labels) Nonpareil+ adds to the cards it saves, and notes of your own. A card with
  more steps than its first line says is not read.

Insert Card also reads cards saved as `.txt` or `.dat`, for example
by other HP-65 emulators. They're the same format. The HP-67 and HP-97 cards are
different: they hold the recorded magnetic strip as XML, so one card serves both
models.

To make your own card library, put your saved cards in one folder with a
`manifest.xml` that lists them. A card needs a pac declared in the manifest, an
ID, a title, its file and a provenance; the steps and the five key labels are
optional:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<library version="1">
  <pac id="mine" name="My HP-65 programs"/>
  <card>
    <pac>mine</pac>
    <id>MY01</id>
    <title>Day of the week</title>
    <file>day-of-week.prog</file>
    <provenance>My own program</provenance>
    <label key="A">M</label>
    <label key="B">D</label>
    <label key="C">Y</label>
    <label key="D">DAY</label>
    <label key="E"></label>
  </card>
</library>
```

- **Windows:** put the folder in the `cards` folder beside `nonpareil.exe` and
  restart Nonpareil+. Its cards appear in Card Library with the bundled ones.
  Up to 128 collections and 8,192 cards load; the bundled pacs come first, and
  Card Library names any folder it leaves out or whose manifest it can't read.
- **Web:** **Import library ZIP…** takes a ZIP of the folder. You can also
  record a card, label it with **Label Card…**, then **Add card snapshot to
  library**, and **Export my library ZIP** for a portable copy.
- **Android:** record a card, then Card library → **Capture returned card**.

Saved states preserve calculator memory and firmware
selection. In the browser, export a state file to keep a portable copy.
A state file (`.nst`) opens on Windows, Linux, macOS, Android and in the browser,
whichever of them saved it, and brings its calculator to the front. The
printed paper is a file of its own and does not travel in the state file.
When a state file opens another calculator, what that calculator held before is
kept, the newest five of each: on Windows, Linux and macOS as `MODEL-saved-TIME.nst` in
the folder of the automatic saves (`%LOCALAPPDATA%\NonpareilPlus\Autosave`, or
`autosave` in the application's data folder), which Open State opens; in the
browser and on Android, Open state lists them.

**Program Debugger** follows calculator program steps. **Internal Debugger**
follows firmware instructions. Open either from Tools on Windows, from the
tool panel on Web, or from Debug on Android. Open Stack and Registers alongside
the listing to see the effect of each step.

The Program Debugger shows wall-clock milliseconds and emulated cycles from
resume to the next breakpoint, manual pause or return to idle. Each single
step starts its own interval. Over and Out include the instructions they
traverse. The reading stays fixed while paused.
[Debugger controls](doc/native/debugger.md)

### Faces and optional faceplate pacs

Every calculator opens on its vector face, measured from Eric Rechlin’s Real
Calcs photographs. Some faces have variants, such as the HP-35’s four versions
or DM Style on the Voyagers: choose them under **View → Variant** (on Android
**Calculator → Variant**, on the web **Variant**).

Faceplate pacs add more appearances. Classic Nonpareil adds 18 appearances from Nonpareil 0.78 and 13 from Eric Smith’s
upstream repository. Photo adds 37 photographed faces courtesy of Eric Rechlin.
On a Photo face, click or tap a printed slider legend to select that position.
Slide the power switch to OFF to turn it off.
A skin change keeps the calculator running with its selected
firmware. If a saved skin is removed, the bundled face opens on the next launch.

| Platform | Install and select | Remove |
| --- | --- | --- |
| Windows | Extract the pac ZIP beside `nonpareil.exe`, reopen the app and choose **File → Select skin**. | Delete the pack’s folder under `faceplate-pacs` and reopen the app. |
| Web | Extract the pac ZIP beside `index.html`, reload and choose it under **Appearance → Faceplate**. | Delete the pack’s folder under `faceplate-pacs` and reload. |
| Linux | Extract the pac ZIP into `~/.local/share/nonpareil-plus/Nonpareil+`, reopen the app and choose **File → Select skin**. | Delete the pack’s folder under `faceplate-pacs` there and reopen the app. |
| macOS | Extract the pac ZIP into `~/Library/Application Support/nonpareil-plus/Nonpareil+`, reopen the app and choose **File → Select skin**. | Delete the pack’s folder under `faceplate-pacs` there and reopen the app. |
| Android | Install the companion APK, reopen Nonpareil+ and choose **Calculator → Select skin**. | Uninstall the companion in Android Settings and reopen Nonpareil+. |

The web distribution’s `serve.py` discovers installed pacs. On static hosts,
Classic and Photo are discovered directly on reload. For other pacs, run
`python3 serve.py --index-pacs` after installing or removing them and publish
the updated catalog. Open `?debug=pacs` to list discovered pacs in About. Choose **Default** to select a built-in **Variant**.
Windows remembers the window scale for each calculator and skin pack. At 1×
on Windows and web, a bitmap pac uses one screen pixel per image pixel.
Pac authors can find the manifest and build instructions in the source tree’s
`FACEPLATE-PACS.md`.

## System appearance

On Windows, Nonpareil+ follows the **app mode** in Settings → Personalization →
Colors. Changing it updates open windows, including tool panels, lists, text
fields and status messages. Windows 10 and 11 can also supply dark title bars,
popup menus, buttons and scrollbars. The menu bar, list headers, and the shell's
Open and Save dialogs use the appearance supplied by the installed Windows
theme. Windows high contrast takes precedence. Older systems and Wine use
their available native controls when dark theme parts are missing.

The web frontend follows the browser’s color-scheme preference for its
header, tool panels, dialogs and form controls. Its light setting retains
the original charcoal palette. On Android, the menu drawer and Material
dialogs follow the system night setting. Tool content shared by a dialog
and the side pane uses the same colors in both places.

Calculator faces, displays, back labels, magnetic cards and printed paper
keep their original colors in either mode. They depict the calculator and
its media, independently of the surrounding controls.

## Build the Linux version

Install Qt 6 development files (`qt6-base-dev`) and `libpulse-dev` as well, then configure with
`-DNP_QT=ON`; the program is `nonpareil-plus` in the build folder, next to the prepared faces
(`build/all-calculators`, found with `--faceplates FOLDER`). `make run` starts that
program the same way (`tools/make_run.sh`); extra arguments go to the program, and a
symlink named for a model opens that calculator. `ctest -R qt-ui` runs the headless tests
(`QT_QPA_PLATFORM=offscreen`). `tools/package_linux.py` makes the `.deb` and the AppImage's directory.
The Qt front end is in `native/qt/`; it reaches the core only through `native/qt/qt_bridge.h`.

## Build the macOS version

Install the Xcode Command Line Tools, then Homebrew. From the source tree:

```sh
cmake -P cmake/brew_deps.cmake
cmake -S . -B build/qt-macos -G Ninja -DNP_QT=ON
cmake --build build/qt-macos --target brew-deps
cmake --build build/qt-macos
```

`cmake/brew_deps.cmake` runs `brew install` for `cmake`, `ninja`, `bison`, `flex`, `libxml2`,
`python`, `pkgconf` and `qtbase`. A formula that is already installed stays installed.
The `brew-deps` target does the same after the project has configured. Homebrew’s `bison`
and `flex` are keg-only; CMake finds them from `brew --prefix`. The host build uses the
Command Line Tools SDK libxml2: Homebrew’s 2.15 no longer provides the SAX header this
tree includes. The program is
`nonpareil-plus` under `build/qt-macos/native/qt/`. Open a calculator with
`--faceplates build/all-calculators`.
`ctest -R '^qt-'` runs the headless tests
(`QT_QPA_PLATFORM=offscreen`). Settings are an INI file under `~/.config/nonpareil-plus/`;
saved states and faceplate pacs are under
`~/Library/Application Support/nonpareil-plus/Nonpareil+/`.

`make dmg` builds `dist/nonpareil-plus.dmg` (`tools/macos_packages.sh`): a
universal `Nonpareil+.app` (Apple silicon and Intel) for macOS 14.4 or later. It
downloads the official Qt 6.12.1 kit and puts it into the app. The app is signed
ad hoc only, so macOS may refuse its first start on another Mac.
`make deploy` runs the existing tests, then publishes that DMG with
`gh release upload`. Everyday `make` stays the Homebrew development build.

## Build from source

On a Linux build host, install a C toolchain, CMake 3.20 or later, Ninja,
Bison, Flex, libxml2 development headers and Python 3. On macOS, install the
Command Line Tools and run `cmake -P cmake/brew_deps.cmake`. The host build
compiles the core and command-line tools and prepares model and library assets.

```sh
cmake -S . -B build/native-small -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DNP_SMALL_BUILD=ON
cmake --build build/native-small
cmake -S . -B build/native-small
cmake --build build/native-small
```

The host build prepares `build/runtime/calculators/<model>/` for firmware and
`build/runtime/faceplates/<faceplate>/` for artwork and KML. The KML's
`global model` selects the calculator. The second configure registers tests
that use the prepared calculators.
You can open a model with the host CLI using
`build/native-small/np-native-test build/runtime/faceplates/15c-adaptive/15c.kml`.
`make` builds that host tree; on macOS it also builds the Qt front end.

**Tests**. `make run` starts the desktop calculator from the build (`tools/make_run.sh`).
`make check` (`tools/check.sh`) builds and runs the default tests:
every model's emulation, debugger and display checks, and the face, card, book
and module sweeps on a representative sample of models, sizes and cases (about
15 CPU-minutes). `make check-full` (`tools/check.sh --full`) configures with
`-DNP_RELEASE_TESTS=ON`, which adds the release-only tests (label `release`):
the same sweeps on a larger sample of faces, cards and books and on every
HP-41 module, and the checks that generated files are current
(tools/ctest_areas.md says what the sample holds). Run it before a release. Both also build the
Nonpareil-Lite pages and check their sizes (`tools/check_lite.sh`), which needs
Emscripten. A test that was skipped, whole or in part, is not a test that passed: when something was
left out (no node, no Android SDK, no Emscripten ...), the last line says `NOT COMPLETE` and names it, and the
exit status is 77. `NP_ALLOW_SKIP="TEST:REASON"` allows one reason of one test, and the last line names it. In a build directory,
`ctest -L <area>` runs one area (tools/ctest_areas.md). Many checks run as one
CTest entry per area (a batch); `python3 tools/ctest_batch.py
<build>/ctest-batches/<batch>.tsv --only <regex>` runs some of its cases, and
`--list` lists them.

**Windows**. Install MinGW-w64 and cross-compile the executable.

```sh
cmake -S . -B build/win64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake \
  -DNP_FETCH_XML=ON -DNP_SMALL_BUILD=ON -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build/win64 --target nonpareil
```

For the x86 build, use `cmake/mingw32.cmake` and a separate build directory,
for example `build/win32`.

**Android**. Set `ANDROID_HOME` to your Android SDK and use JDK 21. Install
SDK platform 35, build-tools 35.0.0, NDK 27.2.12479018 and SDK CMake 3.22.1.
Keep Bison, Flex and Python 3 on the build host's `PATH`.

```sh
mkdir -p android/app/src/main/assets/calculators
python3 tools/prepare_all.py --tools build/native-small
(cd android && ./gradlew :app:assembleRelease)
```

The APK is at `android/app/build/outputs/apk/release/app-release-unsigned.apk`. It is not signed, so it does not
install as it is. To try your own build, use `:app:assembleDebug`: `outputs/apk/debug/app-debug.apk` is signed with
your debug key. Android does not install it over the published app.

**Web**. Activate the [Emscripten SDK](doc/native/build-toolchains.md), then
build and package the WebAssembly runtime with the prepared assets.

```sh
emcmake cmake -S . -B build/wasm -G Ninja -DNP_FETCH_XML=ON
cmake --build build/wasm --target web_frontend
python3 tools/package_web.py --build build/wasm \
  --calculators build/all-calculators
```

From a Git checkout, assemble the Windows ZIP, APK and source ZIP in
`dist/` after the Windows and Android builds. The packager uses Android build-tools 35.0.0
to align the release APK after setting its ZIP metadata. The APK stays unsigned until
`tools/sign_release.py` signs it.

```sh
python3 tools/package_native.py --windows-build build/win64 \
  --windows-x86-build build/win32 \
  --calculators build/all-calculators \
  --apk android/app/build/outputs/apk/release/app-release-unsigned.apk
```

The packager refuses a VERSION whose name or Android code another published
build already used (`tools/check_version.py`). It also leaves files that must not be
redistributed, and development records, out of the source ZIP
(`tools/source_policy.py`). [RELEASING.md](RELEASING.md) has the full checklist,
and [doc/native/release-signing.md](doc/native/release-signing.md) describes
the signing keys.

### Package timestamps

Build release packages from a full Git clone. ZIP and APK entries store UTC
committer times, with exact seconds in the extended timestamp field and even
seconds in the DOS header. Directories use the newest file below them.
Copied files, including renamed licenses, faces, fonts, modules and program
listings, use the last commit that touched their source path. The source
archive includes tracked files and the libxml2 tree pinned by CMake.

Generated files use the last change to their generator. Compiled Windows,
WebAssembly and Android native binaries and pinned libxml2 files use
`CMakeLists.txt`. Android bytecode and generated resources use the app's
Gradle recipe, and packaged Android resources with a tracked source use that
file. Prepared KML uses `tools/prepare_models.py`. Generated bitmap orientation
variants in development packages use `tools/layouts.py`. Firmware uses
`src/build_ncd.c` or the HP-01 importer. The runtime model manifest, card
vectors, program catalog, and Web readme use their respective layout, card,
library, and Web packaging scripts. The combined module notice and Web version
file use their newest input. The Web checksum manifest uses the newest file it
covers. Classic pac contents use the converter that pins both upstream
archives. The APKs are normalized before 16 KiB alignment and signing.

After building the packages, run `python3 tools/check_package_times.py dist`
to verify every entry against individual Git history lookups. It covers the
faceplate pacs and the Lite ZIP too, and stops at a file it has no rule for.

## Repository layout

| Path | Contents |
| --- | --- |
| `src/`, `native/` | Simulator, shared rendering and peripheral support, Windows frontend and WebAssembly and Android bindings |
| `web/`, `android/` | Browser interface and Android application |
| `nui/` | Model KML layouts, stock bitmap skins and artwork |
| `pacs/adaptive/` | The default faces (`faces/`: the `.face`, KML and font files) and their notes |
| `ncd/`, `roms/` | Model definitions, firmware, module files and their source notes |
| `pacs/cards-*/`, `pacs/card-vector/` | HP-65 and HP-67/97 card manifests, data and vector artwork |
| `pacs/pacs-hp41-applications/`, `pacs/programs-*/` | HP-41 pac examples and program books |
| `tools/`, `tests/`, `doc/` | Asset generation, packaging, tests and documentation |

The packages include adaptive skins and applicable alternate orientations.
The source tree also contains stock bitmap skins. See the
[card catalog](pacs/CATALOG.md) for how the collections are organized.

## Licenses and credits

Eric L. Smith created Nonpareil. Eric Rechlin supplied calculator reference
photos, artwork, fonts and firmware research. Hewlett-Packard authored the
original application pacs. The card manifests credit the people who
transcribed them. Bernhard Emese (panamatik.de) wrote the Panamatik LP
firmware and allows free use of it; see [third_party/panamatik](third_party/panamatik/LICENSE.txt). See [CREDITS](CREDITS) for contributor and component credits.

Simulator and frontend files carry GPL notices, including GPL-2.0 and
GPL-3.0 terms. Model assets and fonts have their own notices, including
Creative Commons and font licenses. See [COPYING](COPYING),
[LICENSES](LICENSES), file headers and the notices beside each source. The
HP-41 back labels use embedded TeX Gyre Heros, and the vector card renderer
uses DejaVu Sans Condensed as a fallback to Heros. See the
[back-label sources](doc/native/back-labels-sources.txt) for the reference artwork.

HP, Hewlett-Packard and their logos are trademarks of HP Inc or Hewlett Packard Enterprise Company.

## Records under pacs

Records under `pacs/` also name logs, screens and results of test runs without a link; those files are not in this repository.
