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

The firmware menu offers the HP-01 patent version, early HP-35 and HP-45 versions,
the HP-80 patent version (the default) and Teenix's regular version, HP-12C Improved,
HP-15C CE and CE 15.2, and HP-16C Extended Memory and 16C+. The HP-10 uses
Tony Nixon's replacement firmware. The HP-95C uses reconstructed firmware.

**HP-80 patent version.** In scientific notation, CHS can display a negative
exponent incorrectly. The value stays correct. Press **x↔y twice** to restore
the display, as described in the *HP-80 Owner's Handbook* (00080-90001
Rev. 4/73, page 68).

**Warning for Teenix's regular version.** CHS can overwrite the stored number
and change the next result. For example, `7 STO 5 CHS RCL` gives `-5.00`
instead of `7.00`. CHS can also display a positive exponent incorrectly.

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
keyboard goes to it as text, and PC keys stand for its other keys (F1 to F11,
the arrows, Shift and Ctrl held for SHIFT and CTL, Caps Lock for its LOCK).
On Windows, Linux and macOS, F12 held runs it at 16× speed, as on every model.
Its clock is set from the computer's at a cold start. **Large Screen** adds
an HP-IL video interface whose 80-column screen fills the display, as in Emu71+.
On Windows, choose **View → Variant → Large Screen**.
On the web, choose **Appearance → Variant → Large Screen**.
Emu75's HP-IL drive, printer and DOSLINK are on its
loop, and HP-75 Modules holds the Math and I/O ROMs, other ROM images, the
8 KB memory module and the Expansion Pod. Its Program Library has the
Users' Library Solutions books Math I, Math II, Math III, Statistics, Test
Statistics, Electronics, Finance, Real Estate, Games I, Games II and Graphics:
loading a program types it in as a BASIC file. See [the HP-75C](doc/package/doc/hp75.md).

## Run a package

- **Windows**. Extract the entire `*-win64.zip` for x64 or `*-win32.zip` for x86
  and run `nonpareil.exe`. Keep the extracted directories beside the executable.
- **Linux**. On Ubuntu 24.04, Debian 13 or newer, install the `.deb` with
  `sudo apt install ./nonpareil-plus-<version>-amd64.deb`, then run `nonpareil-plus`
  (or pick Nonpareil+ in the application menu). Or run the one-file `*.AppImage`:
  `chmod +x` it and start it; nothing is installed. It uses Qt 6 (see `Qt-notice.txt`).
- **macOS**. Open the DMG on macOS 14.4 or later, drag **Nonpareil+** to
  `/Applications`, and open it there. Because the app is currently not signed or
  notarized, macOS is likely to block the first run. Check that you downloaded
  it from a trustworthy source, then go into **System Settings** to unblock it.
  On recent versions of macOS, that is in the Privacy & Security section;
  scroll down to the bottom and find the line that says
  `"Nonpareil+" was blocked to protect your Mac.` Click the `Open Anyway`
  button on that line; that will bring up *another* dialog where you will have
  to click a *different* `Open Anyway` button, then likely authorize it with
  your password or a biometric. [Building from source](#build-the-macos-version)
  bypasses all this hassle.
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
screen. **Zoom In** (Ctrl+=) and **Zoom Out** (Ctrl+-) at the top of the
menu take you to the next size up or down.
A calculator opens at the largest size
of at least 1× that keeps it no taller than half the screen: 1.8× on a 4K
screen at 100%. Where 1× is already taller than that, it opens at 1×, or at the
largest size that fits if 1× does not. **Default Zoom** (Ctrl+0) returns to that
size. A size you choose or drag to is remembered for that model and face. On
the Photo and Classic faceplates, 1× is the photograph's own pixels. With the
title and menu bars hidden, dragging an edge snaps those faceplates to 0.5× and
to 1×, 1.5×, 2× and so on; the other faces take any size.

On the web, **Zoom** defaults to **Fit**. The menu offers the same steps
through at least 3×. You can choose a size larger than the screen.

On Windows, Linux and macOS, **View → Keep Proportions** is on by default.
Your choice in 1.0 still applies. On a Default face, hold Ctrl while dragging
an edge or corner to reverse the setting for that drag. On Linux and macOS,
the calculator keeps its shape while you drag with Keep Proportions on.
The window fits the calculator when you stop.

**Compact mode** shows a Default face without its case: just the display, the
switches, the keys and their legends (and a printing calculator's paper),
cropped to the innermost panel around them. The case and its plastic border,
the band above a Voyager's display, the rails or ring around the keyboard,
the wordmark and the margins are left out, with the same margin left and
right. A printing desktop keeps the lower half of its paper, where new lines
appear, and a portrait Woodstock keeps room under its keys for a Panamatik
board's name. It is off at first and remembered for each model.
On the HP-01 watch it shows the crystal alone, without the band or the case.

On Windows, choose **View → Compact Mode**. The window shrinks around the
keys, which keep their size at each zoom level.
On Android, choose **View → Preferences → Compact mode**.
Both gray out this option on Photo and Classic faceplates.
On the web, open **Appearance** and check **Compact**. This option is
hidden on Photo and Classic faceplates.

**Show Keyboard Mappings** works on vector faces with keys, including the
Default face. Each calculator key shows the computer key that presses it
in a box like [Tab], [Esc], [A] or [7]. If two keys press it, both appear
side by side ([A] [Q]). The original legends stay visible, faded, under
the boxes. The names follow the Semantic or Alphabetic map and any
keyboard overlay. The setting is grayed out on Photo, Classic and other
bitmap skins, and on faces without keys, such as the HP-75C's collapsed
Large Screen.

On the desktop, choose **Help → Show Keyboard Mappings**. On Android,
choose **Help → Show keyboard mappings** for a hardware keyboard. Both
start with the labels off. On the web, open **Keyboard labels**. The
**Show keyboard mappings on the keys** box starts checked, and the labels
appear only while the panel is open. Each model remembers your choice.

Use the Card Library for HP-65 and HP-67/97 magnetic cards. **Show card**
(**Show selected card** on the web, **Show** beside **Load card** on Android)
puts the selected card above A–E without reading it. Memory is unchanged, and
the card stays in the window while you load others from the same program. Loading a card
from another program or choosing Remove Card takes it away. Use the
Program Library for loadable program listings, or the HP-41 Modules menu for
HP-41 application pacs; its **Browse Modules…** opens the HP-41
Modules Browser, which describes every bundled module.

The HP-41 and HP-15C have keyboard overlays. On Windows, choose
**View → Overlay**. On the web, select the **Adaptive** faceplate and
open **Overlay** on the toolbar. The files are in the `overlays` folder beside
`nonpareil.exe` or `index.html`. Edit one, or add your own and list it in
`overlays/overlays.xml`. [overlays/README.md](nui/overlays/README.md)
describes the format (the folder is `nui/overlays` in the source).

On the HP-65, HP-67 and HP-97, switch to **W/PRGM** to record a program.
Reading a blank card in **RUN** can erase steps. If a warning appears,
cancel to keep the program.

On the HP-41, **Read Card** opens a `.raw` program card without a reader
module. Use **Tools → Read Card** on the desktop or **HP-41 → Read card…**
on Android. If the last program has no END, you’ll be warned before it’s
replaced. To keep it, cancel and press **GTO . .** first. You can also
use **Import** in Program Memory to add a program.

For the **Wand**, plug the **HP 82153A Barcode Wand** into a free HP-41 port.

- On Windows, Linux and macOS, use **Tools → HP-41 Modules**, then **Tools → 82153A Barcode Wand...**.
- On the web, use **Modules**, then the **Wand** pen button beside it.
- On Android, use **HP-41 → HP-41 modules**, then **HP-41 → Wand...**. With
  the side pane closed, the tool fills the screen.

All sections start closed. Open **My programs** (CAT 1) for the XEQ and GTO
entries for your global labels. The list updates as you enter, load, read or
delete programs. **Module functions** (CAT 2) and **Functions** (CAT 3) follow.

**Characters** lists the symbols the HP-41 can show first. The other
rows explain what the display shows for those printer symbols.

Click or tap a key, function, program or constant once to scan it. The
confirmation clears after a few seconds. Errors stay until your next action.
Type in **Search, or type your own data** to filter the list. One or two
characters match the text on each line. From three characters on, search
also checks group names, module names and alternate spellings. To scan the entry
itself, choose **Number**, **ALPHA text** or **Append to ALPHA**. On a small
Android screen, tap **Scan as…** for these choices. See the
[Wand guide](doc/native/v41-card-wand.md) for examples. Lite has no Wand tool.

An HP-41 with the HP-IL module can talk to the Virtual HP-IL programs for
Windows, such as ILVideo (a video interface) and ILDoslink (file transfer),
through **Tools → Virtual HP-IL**. The
[Virtual HP-IL primer](doc/package/doc/virtual-hpil.md) shows how to set the ports
of each program so that they form a loop.

[HP-65 program cards](doc/package/doc/hp65-cards.md) describes the card files and how to make
your own card library.

By default, Windows, Linux and macOS save a calculator you have used when you close
its window. If you turned off **Auto Save On Exit** in Settings in 1.0, it
stays off. With this option off, the app asks whether to save changes when
you close the window. Opening another calculator or a state file after a
change also prompts you, unless **Auto Save Files** is on.

Saved states preserve calculator memory and firmware
selection. In the browser, export a state file to keep a portable copy.
A state file (`.nst`) saved with built-in firmware opens on Windows, Linux,
macOS, Android and in the browser and brings its calculator to the front.
If you use your own firmware, open the state on a desktop with that same
firmware installed under its original file name. Printed paper is a file
of its own and does not travel in the state file.

To recover a calculator after opening a state file, look for a backup
of the current model. On Android, **Open state** lists up to five backups
from opening files. On the web, use **Open state**.
It keeps the five backups most recently made or opened, plus any others
made or opened within 24 hours of the latest.

On the desktop, use **File → Open State** and look for the model and date.
Automatic saves are on unless **Auto Save On Exit** and **Auto Save Files**
are both off. A new calculator that nobody used is not saved.

- **Windows.** In `%LOCALAPPDATA%\NonpareilPlus\Autosave`, sort by date
  modified. Each session has its own files named `TIME-PID-MODEL.nst`.
  For example, look for names ending in `-15c.nst` for an HP-15C. Earlier
  sessions keep their names even if you decline to resume. Of the sessions
  that each resumed the one before, the newest ten files stay. The program
  deletes only a file that it wrote itself and that is still as it wrote it.
  Files of version 1.0 and your own stay. A second window
  can have a file ending in `.companion.nst`. If you open the current
  autosave itself with **Auto Save Files** on, look for `-before-restore-`
  in the recovery file's name.
- **Linux and macOS.** Look in `autosave` and `state` in the application's
  data folder.

When opening a state would replace a desktop save, look for a backup named
`MODEL-saved-TIME.nst` in the autosave folder. The five newest backups that this
version made are kept per model. If starting fresh would overwrite an earlier
save, the program keeps it as `MODEL-kept-TIME.nst` in the original folder.
On Linux and macOS it also does this when resuming one calculator would
overwrite a different saved state. These copies are kept indefinitely.

**Program Debugger** follows calculator program steps. **Internal Debugger**
follows firmware instructions. Open either from Tools on Windows or from
Debug on Android. On the web, choose **Program debugger** or **Internal
debugger** in the toolbar. Open **Stack and registers** alongside the
listing to see the effect of each step.

The Program Debugger shows wall-clock milliseconds and emulated cycles from
resume to the next breakpoint, manual pause or return to idle. Each single
step starts its own interval. Over and Out include the instructions they
traverse. The reading stays fixed while paused.
[Debugger controls](doc/native/debugger.md)

### Faces and optional faceplate pacs

Every calculator opens on its vector face, measured from Eric Rechlin’s Real
Calcs photographs. Some faces have variants, such as the HP-35’s four versions
or DM Style on the Voyagers. On Windows, choose **View → Variant**.
On Android, choose **Calculator → Variant**.
On the web, choose **Adaptive** under **Appearance → Faceplate**, then
pick a built-in **Variant**.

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
the updated catalog. Open `?debug=pacs` to list discovered pacs in About.
Windows remembers the window scale for each calculator and skin pack. At 1×
on Windows and web, a bitmap pac uses one screen pixel per image pixel.
Pac authors can find the manifest and build instructions in the source tree’s
`FACEPLATE-PACS.md`.

## Use your own firmware on Windows, Linux or macOS

1. Save your calculator. Switching firmware clears its memory.
2. Put your modified NCD beside the original in `calculators/<model>/`, or
   beside the KML you open. Keep the original file. For example, put
   `10c-my_rom.ncd` beside `10c.ncd`. After the model and hyphen, use
   1 to 40 letters (A–Z or a–z), digits, hyphens or underscores.
3. Open the calculator and choose **File > Firmware > 10c-my_rom**.
   Your files appear in name order after the built-in choices.

Opening **File** checks the calculator folder and the folders of its
installed faceplates. Changing the faceplate keeps your firmware.
Use a different name for each version because a saved calculator identifies
it by name. If a network folder is unavailable, the menu may wait for
the system to time out.

Keep the file with its original name. A saved calculator needs that firmware
to reopen. If the file is missing, put it back and open the state again.
If the file is beside a KML outside the installed faceplates, open that
KML first or move the firmware to the calculator folder.

## System appearance

On Windows, Nonpareil+ follows the **app mode** in Settings → Personalization →
Colors. Changing it updates open windows, including tool panels, lists, text
fields and status messages. Windows 10 and 11 can also supply dark title bars,
popup menus, buttons and scrollbars. The menu bar, list headers, and the shell's
Open and Save dialogs use the appearance supplied by the installed Windows
theme. Windows high contrast takes precedence. Older systems and Wine use
their available native controls when dark theme parts are missing.

By default, the web page follows the browser’s color scheme for the header,
tool panels, dialogs and form controls. Light mode uses cream backgrounds
and dark text.

On Android, the menu drawer and Material dialogs follow the system night
setting. Tool content shared by a dialog and the side pane uses the same
colors in both places.

Calculator faces, displays, back labels, magnetic cards and printed paper
keep their original colors in either mode. They depict the calculator and
its media, independently of the surrounding controls.

## Build the Linux version

Install the Qt 6 development files (`qt6-base-dev` and `qt6-multimedia-dev`) and configure with
`-DNP_QT=ON`; the program is `nonpareil-plus` in the build folder, next to the prepared faces
(`build/all-calculators`, found with `--faceplates FOLDER`). `make run` builds it
with these options and starts it (`tools/make_run.sh`); `make run ARGS="15c"` opens a model
or a state file, and a symlink to the script named for a model opens that calculator. `ctest -R qt-ui` runs the offscreen window tests
(`QT_QPA_PLATFORM=offscreen`). `ctest -R qt-audio` uses `pulseaudio` and `pulseaudio-utils` to record a tone before and after restarting a private server. `tools/package_linux.py` makes the `.deb` and the AppImage's directory.
The Qt front end is in `native/qt/`; it reaches the core only through `native/qt/qt_bridge.h`.

## Build the macOS version

Install the Xcode Command Line Tools and Homebrew. If you do not have CMake,
run `brew install cmake` first. Run these commands in the source tree.

```sh
cmake -P cmake/brew_deps.cmake
cmake -S . -B build/qt-macos -G Ninja -DNP_QT=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/qt-macos --target brew-deps
cmake --build build/qt-macos
```

`cmake/brew_deps.cmake` runs `brew install` for `cmake`, `ninja`, `bison`, `flex`, `libxml2`,
`python`, `pillow` (for the app's icon), `pkgconf`, `qtbase` and `qtmultimedia`. A formula that is already installed stays installed.
The `brew-deps` target does the same after the project has configured.
Both the regular Mac Qt build and `make dmg` use Pillow and Apple's `iconutil`
to build the icon from `native/macos/icon.png`. If CMake finds a different
Python, add `-DPython3_EXECUTABLE="$(brew --prefix)/bin/python3"` to the
`cmake -S` command. Homebrew’s `bison` and `flex` are keg-only.
CMake finds them from `brew --prefix`. The host build uses the
Command Line Tools SDK libxml2. The program is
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

`--mod PATH[:PORT]` plugs an HP-41 module and `--program PATH` loads a
Program Memory file (an HP-41 `.raw`, or a listing on the other programmable
models). Either flag may be repeated. Modules are plugged first, then the
programs are loaded, so one launch can start an HP-41 with both. On their
own they open the desktop window. With Single Instance on, a second launch
only raises the running window. Firmware names such as `15c-192` and
`25c-lp` open that firmware.

To run without a window, use `--keys` to press keys, `--show` to print
the display, or `--expect` to print it and check the result. The first
two Linux examples add 2 and 3. In the third, replace `myprog.raw` with
the path to your HP-41 program.

```sh
nonpareil-plus 15c --faceplates build/all-calculators --keys "2 ENTER 3 +" --show
nonpareil-plus 15c --faceplates build/all-calculators --keys "2 ENTER 3 +" --expect "5.0000"
nonpareil-plus 41cv --faceplates build/all-calculators --mod TIME.MOD --program myprog.raw --show
```

`--switch N=POS` overrides a face switch; `--timeout` is in seconds. Windows
uses the same flags with a slash: `nonpareil.exe 15c /keys "2 ENTER 3 +" /show`.
In cmd.exe, use `start /wait "" nonpareil.exe 15c /show` to wait for the exit status.
`/console` remains the debugger.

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
`make` builds that host tree. On macOS it also builds the Qt front end,
which needs [Pillow for the icon](#build-the-macos-version).
Windows, Linux and Android builds use the icons in the source tree.
To [regenerate them](doc/native/regen-all.md#application-icon) or run the
`app-icons` test, install Pillow and NumPy for the Python interpreter you use.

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
emcmake cmake -S . -B build/wasm -G Ninja -DNP_FETCH_XML=ON -DNP_SMALL_BUILD=ON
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

The code from Nonpareil is GPL version 3, the new code of Nonpareil+ is GPL
version 2 or later, and the programs are distributed under GPL version 3; see
[LICENSING.md](LICENSING.md). Model assets and fonts have their own notices, including
Creative Commons and font licenses. See [COPYING](COPYING),
[LICENSES](LICENSES), file headers and the notices beside each source. The
HP-41 back labels use embedded TeX Gyre Heros, and the vector card renderer
uses DejaVu Sans Condensed as a fallback to Heros. See the
[back-label sources](doc/native/back-labels-sources.txt) for the reference artwork.

HP, Hewlett-Packard and their logos are trademarks of HP Inc or Hewlett Packard Enterprise Company.

## Records under pacs

Records under `pacs/` also name logs, screens and results of test runs without a link; those files are not in this repository.
