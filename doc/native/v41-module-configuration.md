# HP-41 module configuration UX

Covers module **Up/Down** order, **New** asking whether to
remove modules (V41 R9L File/New), and **UTF-8 FAT names** (V41 R9N Module
Info). Decision (November 13, 2026): option (C). Keep Nonpareil's
physical-port placement now. Up/Down reorders ports. V41's first-fit "rack"
placement (B) is deferred until the own configurations show they need it.

## Placement: physical ports, compared with V41 first-fit

Nonpareil places module *n* in HP-41 port *n*: pages 8+2(n−1) and 9+2(n−1),
like plug-in modules on a real HP-41. MOD position codes are honoured within
the port. ANY uses the port's first free page, LOWER/UPPER and ORDERED use the
port's pages in order, EVEN uses the first page and ODD the second, and fixed
pages 0–F are placed exactly (a fixed page 8–F also fixes the port).

V41 R9O (`HP41File.cpp` LoadMOD) keeps an ordered module list and packs pages
**first-fit from page 8** in that order, independent of ports. The two agree
when every module fills its port and differ otherwise.

`tools/compare_v41_placement.py` (reference model `tools/v41_placement_reference.py`,
probe `np-module-placement-probe`) loads 600 random ordered pairs of the V41
R9O corpus MODs that load alone on the 41CV (127 of 138) and compares every
module's (bank, page) placement with the V41 model. Seed 1:

| Result | Pairs |
| --- | --- |
| identical placement | **221** |
| different placement | **358** |
| V41 model fails (unmodelled W&W RAMBOX / HEPAX RAM overlay) | **5** |
| both fail (address space or fixed-page conflict) | **16** |
| only Nonpareil fails | 0 |

(JSON with every pair)

Two worked examples from that run:

1. `ALPHA.MOD` then `STRESS.MOD` (both one ANY page). V41: pages **8** and **9**.
   Nonpareil: pages **8** and **A**, because port 2 starts at page A.
2. `CCD-OSX.MOD` (one LOWER-coded page) then `ADVANTAGE.MOD` (a LOWER/UPPER
   pair in bank 1 plus an UPPER page in bank 2). V41: 8, then **9, A, bank 2 A**. Nonpareil: 8, then **A, B,
   bank 2 B**; the 8K module starts its own port.

Most differences are this kind: V41 packs a 4K module beside the previous one,
where a real HP-41 port cannot hold two separate modules. Function access
(XROM/FAT) does not depend on the page. Page-dependent data does, for example
HEPAX file-system pointers and absolute MCODE page references.

**Explicit pages are never relocated.** V41 R9O has no `$PAGE` command (it
rejects it as "no longer supported"), so a V41 configuration can only name a
page through a MOD file's fixed page field. That includes Nonpareil's own
exported MOD2 sidecars. Import places such a module exactly at its page or
rejects the whole configuration, and the calculator is left unchanged.
`np_hp41_lod_error()` explains why, for example "Module FIXC2 needs its fixed
page C (bank 1), which is already occupied by FIXC … nothing was relocated".
All three frontends show this message. A saved session restores the same pages.

## Up/Down

`np_module_move(port, ±1)` swaps a module with the neighbouring port, occupied
or empty, and rebuilds the configuration. Moving up places the module lower in
memory, as V41's Help says ("Moving a module up or down will position it higher
or lower in memory"). Like removal, a move restarted with **cleared calculator
memory** until 0.16; since then module changes keep Continuous Memory as the
hardware does ([hp41-module-memory.md](hp41-module-memory.md)). A fixed-address module cannot change port; the move is refused and
nothing changes. LOD export writes modules in port order, so a reordered
configuration exports and re-imports in its new order.

UI: Win32 **Configure HP-41 Modules** gains *Move up* / *Move down*. On
Android, **Configure HP-41 modules** opens a port, then offers *Move up* (lower
memory), *Move down* (higher memory) or *Remove*. The Web Files tab adds *Move
up* / *Move down* next to *Remove port module*. Every move asks for
confirmation because memory is cleared.

## New HP-41 session

`np_hp41_new(remove_modules)` starts a new session with cleared memory (V41 R9L
File/New), keeping or removing the plug-in modules:
- Win32: **File → New HP-41 Session...** asks *Remove the plug-in modules too?* (Yes/No/Cancel).
- Android: **New HP-41 session** offers *Remove modules*, *Keep modules* or *Cancel*.
- Web: **Files → New HP-41 session…** offers *Clear memory, keep modules*,
  *Clear memory and remove modules*, and *Cancel*. The top-bar **New** opens a
  fresh calculator with empty ports.

## UTF-8 Module Info (V41 R9N)

Module Info reports are UTF-8 and use V41 R9O's own Unicode tables
(`MODFile.c`):
- MCODE FAT names, ROM IDs and the page-view names use `LCDtoASCII`
  (for example `↑` U+2191, `Σ` U+03A3, `µ`, `∡`, `¯`).
- USER CODE labels use the HP 82143A table `wc82143A`. Control codes become
  `×`, `α`, `β`, `≠`, `Σ` and so on, and x̄ gets a combining overline, as in V41.
  Bytes ≥ 0x80 print `~`; V41 reads past its 128-entry table there.
- MOD header strings (title, part number, page name, ID) are converted from
  Latin-1, so the whole report is valid UTF-8.
- The page view pads names to 11 *characters*, not bytes.

Frontends: the Win32 report window is now a Unicode edit control (UTF-8 →
UTF-16). Android decodes the report as UTF-8, replacing its previous Latin-1
decoding. On the Web, **Ports** and the UTF-8 **Page report** appear at the
bottom of **Files** for HP-41 models. Both update when the module configuration
changes. The page report also follows the active banks while Files is visible.

## Tests and results

| Test | Result |
| --- | --- |
| `module-order-explicit-pages` (`tests/module_order.c`, 41CV, synthetic MOD2) | **61 checks**: port placement for ANY, LOWER/UPPER, ODD and ORDERED; Up/Down (lower/higher memory, empty port, boundaries); refused move of a fixed-page module; New keeping/removing modules (RAM cleared); LOD export order after a move and its re-import; explicit fixed page imported exactly; colliding fixed pages rejected with the message and the calculator unchanged; session save/restore keeps explicit pages |
| `module-info-utf8` (`tests/module_utf8.c`) | Latin-1 title → `Café Pac ©`, MCODE name `ΣAµ↑BCDE`, USER CODE `x̄≠Σ`, page view `08: ΣAµ↑BCDE    [ Café Pac ©]` |
| Full host ctest | **497/497**; **498/498** after rebasing onto `553c423` |
| Web, headless Chromium (`tools/test_web_module_configuration.py`, real WASM 41CV) | **13/13**: uploaded modules at pages 8/A, *Move up* swaps ports and memory, *Move down* at the end refused, New keeps then removes modules (and asks), page view and full report in UTF-8, colliding V41 bundle rejected with the reason (log; rebased run also 13/13) |
| MinGW `nonpareil.exe` | builds; **no Windows runtime run** (pending) |
| Android, emulator-5580 (`tests/android/test_module_config.py`, real dialogs) | **PASS** (run 4): *Move up* through Configure HP-41 modules → port → confirm swaps ANYA/ANYB and puts ANYB at page 8; moves past the last port refused; New HP-41 session *Keep modules* then *Remove modules*; UTF-8 Module Info (`ΣAµ↑BCDE`, `Café ©`); the colliding V41 LOD rejected with the reason and the calculator kept. App APK SHA-256 `80b6f898…846f3d` (built at `a56a5a9`). The original APK (`a101af67…f94503`), data and rotation 1/0 were restored and byte-verified, the test package was uninstalled and the app left stopped; the cache listing matched the one taken before the runs (evidence) |

Failed Android runs kept in failed/:
- Runs 1 and 2: invalidated by the 0.13 release harness sharing emulator-5580
  (a `NoSuchMethodError` from mixed installs, then a startup timeout). Not
  product results. The device was handed back as found: the test reinstalled
  its APK (`169cd271…`), uninstalled the test package and left the app stopped.
  `files/`/`shared_prefs/` were absent before and after; the data-restore step
  failed only because the "backup" was tar's error text. Two leftovers of the
  debugger trace test (`cache/v41-trace-{0,32}.txt`) were removed, and that test now writes
  its traces under its removed artifact directory.
- Run 3: `pick port 2`. The test clicked AlertDialog list rows with an
  accessibility click, which these rows do not accept. The gate now injects a
  touch at the row (as the other gates do); the app was unchanged between runs
  3 and 4. Restore verified as in run 4.

## Reproduce

```sh
ctest --test-dir build/native -R 'module-order-explicit-pages|module-info-utf8'
python3 tools/compare_v41_placement.py --probe build/native/np-module-placement-probe \
  --kml build/all-calculators/41cv/41cv.kml --modules /path/to/V41R9/MOD --pairs 600 --seed 1 --output out.json
python3 tools/test_web_module_configuration.py --url http://127.0.0.1:<own port>
python3 tests/android/build_module_config_test.py --sdk <sdk> --output /tmp/wp7-tests.apk
python3 tests/android/test_module_config.py --serial <exclusive emulator> --apk <app apk> \
  --test-apk /tmp/wp7-tests.apk --output <new dir>
```
