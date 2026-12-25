# Nonpareil+ — agent notes

Nonpareil+ emulates pre-Saturn Hewlett-Packard calculators by running their firmware in a shared C core. Windows, Linux (Qt), Android, and WebAssembly frontends share that core. Nonpareil-Lite (`lite/`) is a separate offline HTML build of the stock models.

Read [README.md](README.md) for models, packages, and platform behavior. Read [LICENSING.md](LICENSING.md) before adding or relicensing a source file. Read [tools/ctest_areas.md](tools/ctest_areas.md) before adding or selecting tests.

## Version control

This tree is a **Git** clone. The default branch is `main`. The public repository is [ericrechlin/nonpareil-plus](https://github.com/ericrechlin/nonpareil-plus).

Use Git here (`git status`, `git diff`, `git add`, `git commit`). Topic work happens on `work/<topic>` branches and comes back through a pull request, as [RELEASING.md](RELEASING.md) describes. Do not rewrite Git settings or run destructive history commands unless asked.

Do not commit unless the user asks. Ignore rules live in [`.gitignore`](.gitignore). Keep generated work under `build/` or `dist/`.

## Layout

| Path | Role |
| --- | --- |
| `src/` | Simulator core, assemblers, original Nonpareil sources. Preserve each file's existing license and Eric Smith's notices. |
| `native/` | Shared Nonpareil+ code: faces, cards, programs, peripherals, Win32 frontend, WASM/Android bindings. |
| `native/qt/` | Linux Qt 6 frontend. Reach the core only through `native/qt/qt_bridge.h`. |
| `web/`, `android/`, `lite/` | Browser app, Android app, Nonpareil-Lite. |
| `pacs/adaptive/faces/` | Default vector faces (`.face`, KML, fonts). These are sources: edit them here. |
| `nui/` | Model KML, stock bitmap skins, keyboard overlays. |
| `ncd/`, `roms/` | Model definitions, firmware, HP-41/HP-75 modules. |
| `pacs/` | Cards, program books, Users' Library collections. |
| `tools/`, `tests/` | Generators, packaging, CTest cases. |
| `doc/native/` | Design notes for native behavior. |
| `third_party/` | Vendored code and notices. Panamatik LP firmware stays unmodified. |

The face parser/rasterizer (`native/face.c`, `native/face_raster.c`, plus the headers named in [FACE-SYNC.md](FACE-SYNC.md)) is vendored unchanged by Emu28/42/48+/71 and Face Editor. Change the renderer here. The format half (`NP_FACE_EMBED`) must stay C89 for Visual C++ 6 (`tools/check_face_c89.py`).

## Build

Host tools: C compiler, CMake 3.20+, Ninja, Bison, Flex, libxml2 headers, Python 3. The default host tree is `build/native-small`.

```sh
cmake -S . -B build/native-small -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DNP_SMALL_BUILD=ON
cmake --build build/native-small
cmake -S . -B build/native-small
cmake --build build/native-small
```

The first build prepares `build/runtime/` and related calculator trees. The **second configure** registers tests that need those prepared files.

`make` is that host build (`build/native-small`). `make run` adds the desktop program (on Linux the Qt front end, `-DNP_QT=ON`) and starts it.

Open a prepared model:

```sh
build/native-small/np-native-test build/runtime/faceplates/15c-adaptive/15c.kml
```

C is C11 (`CMAKE_C_STANDARD 11`) except the embedded face sources noted above. Qt uses C++17. Pin Android/Emscripten toolchains as in [doc/native/build-toolchains.md](doc/native/build-toolchains.md). Cross, web, Android, and Linux packaging commands are in README.md and [RELEASING.md](RELEASING.md).

`NP_JOBS` defaults to 2 in `tools/check.sh`. On a shared machine, set `NP_SLOT` as that script describes.

## Tests

There is no hosted CI. Prefer the smallest check that covers the change.

```sh
make check-quick          # tools/check.sh --quick: policy tests, no compiler
make check                # host build + default sampled tests
make check-full           # release sample; needs ANDROID_HOME and Emscripten
```

From a configured build directory, run one area with `ctest -L <area> -j4` (`classic`, `woodstock`, `spice`, `topcat`, `voyager`, `hp41`, `hp01`, `95c`, `cards`, `programs`, `web`, `android`, `win32`, `faces`, `kml`, `display`, `peripherals`, `core`). Run CTest in the build directory, not the source tree.

Many small checks are one CTest batch. List or subset cases with:

```sh
python3 tools/ctest_batch.py build/native-small/ctest-batches/<batch>.tsv --list
python3 tools/ctest_batch.py build/native-small/ctest-batches/<batch>.tsv --only '<regex>'
```

Browser scripts are separate: `python3 tools/run_web_tests.py` (see [README-web.md](README-web.md)). `make check` does not start them.

A skipped test is not a pass. Exit 77 or a line starting with `SKIP` makes `tools/check.sh` print `NOT COMPLETE`. A new test must be started by a check or listed in `tests/by-hand.tsv` with the reason (`tests/test_check_result.py`).

New tests check one behavior in a few seconds. Sample representative faces, keys, or modules; put full sweeps in a release batch. Prefer extending an existing test or batch over a new CTest entry. Keep each area under a minute at `-j4`.

Windows and desktop tests must not move the real mouse, inject input, or steal focus (`tools/check_no_input_hijack.py`). Drive the app with messages posted to its own window.

Face pixel and render hashes (`tests/face-*-pixels.txt`, `tests/face-*-render.txt`) change only on purpose: rewrite them with `np-face-test hashes ... --write` and review the diff.

## Generated files

Do not hand-edit committed generator output. Overlays (Voyager-only; HP-41 overlays in nui/overlays/41 are edited by hand), back labels, keymaps, and the other steps in [doc/native/regen-all.md](doc/native/regen-all.md) are rewritten with:

```sh
python3 tools/regen_all.py
```

To list or check the changes without rewriting:

```sh
python3 tools/regen_all.py --list
python3 tools/regen_all.py --check
```

After a face gains a character, run `tools/subset_face_fonts.py` for every face in that model folder that shares the fonts, and the overlays that sit on them. HP-41CX also needs `tools/embed_hp41_keyboard_fonts.py`. Compact-view rectangles come from `python3 tools/face_compact.py FILE.face`.

## Licenses and user-facing text

New program sources written for this project are `GPL-2.0-or-later`. Put that SPDX line at the top of new C, C++, JS, Java, Python, and shell files, matching nearby files. Do not change the license of an existing file. A file that holds or follows someone else's code keeps that code's license and is listed in `tests/license-kept.txt`. Files without a declaration belong in `tests/license-undeclared.txt`. Adding or removing a counted program source requires updating the counts in `LICENSING.md` (`tests/test_license_inventory.py`).

Do not name Eric Smith as author of work that is not his. Do not put internal tracking labels (issue numbers, worker/reviewer notes, and similar) in shipped copy or user docs (`tests/test_public_copy.py`).

Firmware, fonts, and model assets keep the notices beside them. Redistributed fonts must be in `tools/source_policy.py` `ALLOWED_FONTS`.

## Change checklist

1. Match the surrounding file's style, license header, and naming.
2. Edit sources, then regenerate committed outputs.
3. Add or extend a test for the behavior.
4. Rebuild, reconfigure if the test list or prepared assets changed, and run the matching CTest area plus `make check-quick`.
5. Leave `VERSION` and `CHANGELOG.md` alone unless the task is a release.
