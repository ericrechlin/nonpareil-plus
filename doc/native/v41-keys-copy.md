# Keyboard and Copy LCD parity on Android/Web

Reference: V41 R9O `Help.txt` "KEYS" (SHA-256 `c412963b…09225f7`):
F2–F7 → ON/USER/PRGM/ALPHA/SST/R/S, ESC and Backspace → BACKARROW,
**CTRL copies the LCD**, **TAB activates TURBO**, `,<` and `.>` → `.,`,
**`'"` maps to MULTIPLY**, and clicking the LCD copies it.

**Current keyboard mapping.** Tab is now
the first shift on every platform and Win32 turbo is on Ctrl+Tab or F12; Esc is
ON on the HP-41 (← stays on Backspace). See
[keyboard-mapping.md](keyboard-mapping.md).

Decisions (November 13, 2026):

| Key | Win32 | Android | Web |
| --- | --- | --- | --- |
| Tab | hold-to-TURBO (16×), as V41. Unchanged | **gold shift** (KML `Tab`) | **gold shift** (KML `Tab`) on the calculator. On a toolbar control Tab still moves focus |
| `'` `"` | × | × | × |
| Esc | ← | ← (new `KEYCODE_ESCAPE` → 27) | ← |
| `,` `<` `>` | decimal point | decimal point | decimal point |
| Copy LCD | menu Copy Display Text/Image | menu **Copy display text**, **CTRL alone**, **Ctrl+C** | not added (selectable decoded text exists) |
| Shifted ALPHA reference | Help menu (since 0.16: the back faceplate) | back-label page | new **ALPHA keys** tab (since 0.16: shows the back faceplate) |

The new key maps live in the shared HP-41C/CV/CX KMLs (`nui/nut/41c/*.kml`),
so they apply to every frontend. `native/platform.c` gains the scancode names
`apostrophe`, `quotedbl`, `less` and `greater`. Win32 receives them through
`WM_CHAR` (not run on Windows here). Android has no hold-to-TURBO. Its Tab
mapping is the only physical-keyboard route to the gold shift there.

## Android Copy LCD

`copyDisplay()` puts the decoded display text on the clipboard: the same
`np_display_text` bytes Win32 copies, unpadded and untrimmed (new JNI
`displayText`, returned as bytes and decoded as UTF-8). It works for every
model. Android 13+ shows its own copy confirmation, and older versions get a toast.

Copy shortcuts (the same rule as Windows'
`native/win32_ctrl_copy.h`): **Ctrl alone no longer copies** (that was V41's
"CTRL copies the LCD"). On C's first key-down, `Activity.dispatchKeyEvent`
copies with **Ctrl+C** the display as a value (`np_display_value`, new JNI
`displayValue`; the text when the display holds no value), with
**Ctrl+Shift+C** the display text, and with **Ctrl+Alt+C** (left Alt) the
display as a PNG image, which `ClipboardImageProvider` serves to the app that
pastes it. C auto-repeat, AltGr (right Alt), Meta and Shift+Alt copy nothing.
While the calculator has focus, every Ctrl chord is consumed: none reaches the
calculator or framework defaults. The Edit menu offers all three copies for
touch use. Plain taps on the LCD are unchanged and still reach the calculator.
The cases are `tests/fixtures/ctrl-copy-cases.txt`, run by `KeysCopyGateTest`.

## Web ALPHA keys tab

`native/hp41_alpha_json.h` serialises the existing verified table
(`native/hp41_alpha_reference.h`, already checked against Android's
`BackDiagrams.hp41`) as UTF-8 JSON. `npw_alpha_reference()` returns it for the
loaded model (C/CV layout, or the CX text-editor layout), and returns empty for
other models, as the Win32 menu does. The tab is shown only for 41C/CV/CX. If it
is active when another model loads, the page falls back to Debugger.
The 41CX screenshot is in the repository’s validation records.

## Tests

| Test | Result |
| --- | --- |
| `tests/test_alpha_reference.py` (+ new JSON test) | 4/4. The JSON for C/CV and CX equals the Android Java rows and the native table, and a short buffer fails cleanly |
| `tools/test_web_keys_copy.py`, headless Chromium, real WASM 41C/CV/CX ROMs | **46/46** (log). Per model: `9 Tab c` → 81, `6 ENTER 7 '` → 42, `6 ENTER 8 "` → 48, `12 Esc` → `1_`, `1,5`/`2<5`/`3>5` → 1.5/2.5/3.5, toolbar Tab moves focus with no calculator input; ALPHA tab title, top row, labels and shift legends equal native and Android. 15C: tab hidden, active tab falls back, native reference empty; no page errors. **No clipboard is used.** |
| `KeysCopyGateTest` on emulator-5580 (HP-41CX ROM, real `KeyEvent`s through the window) | **PASS** (log). Same key results as Web. Copy counts: CTRL alone 1, CTRL alone with auto-repeat 1, Ctrl+C 1, Ctrl+C with C repeat 1 (and the calculator C key never pressed), Ctrl+V 0, Ctrl+A 0, Ctrl+Tab 0, Ctrl→Shift 0, Shift→Ctrl 0, left+right Ctrl 0, CTRL alone afterwards 1. Calculator focus is asserted after each case. Each copy equals the shipped decoded LCD; menu copy on 41CX and on HP-15C (`7.0000`) |

Clipboard isolation: clipboard tests ran only inside emulator-5580, which runs
headless (`-no-window`). The gate saved the emulator's prior clip (empty) and
restored it. The runner read the Windows **clipboard sequence number** (a
counter only, never contents) before and after every device run: 15709
throughout. The device runner backed up the installed APK, `files` (states,
calculators, pacs), `shared_prefs` and rotation, restored them, and
byte-verified them after every run. Tested APK SHA-256
`16983151480cdb0c832b7d70d8b02affbc41f74f8d472bf3f3b57e6bc08b9948`.

After the Time-module continuity and HP-65 card changes came in, everything was
rebuilt and rerun: alpha reference 4/4, Playwright **46/46**, emulator gate
**PASS** (APK SHA-256 `1b865d94d45e84ac87f1d8af872157ffd657f8c6a00ef97dc116691dbca2a6d3`; desktop clipboard sequence 15709
before/after; device byte-restored), host ctest **482/482**. The 4 Voyager `calculator-*`
tests exist only when `build/calculators` is prepared.
They are not in this build directory.

Failed runs:
- Web run 1: 43/46. The title check read CSS-uppercased `innerText`. The test now compares DOM text.
- Android gate 1: everything passed except "CTRL alone after the chords" (0 copies). Ctrl chords
  fell through to framework defaults, and Ctrl+Tab moved focus off the calculator. This was
  **confirmed** by rerunning the new focus-asserting test against that APK: it fails at
  "Ctrl+Tab chord: calculator keeps keyboard focus" (`keys-confirm-old-apk`). Fixed by consuming
  every Ctrl chord while the calculator has focus.
- Android gate 2: all CTRL cases passed. The HP-15C check copied correctly, but the freshly opened 15C was
  off (blank LCD). The test now presses ON and asserts `7.0000`.

## Remaining gaps

- Win32 has no CTRL / Ctrl+C keystroke copy (menu only), unlike V41. It needs
  a Windows runtime test. The new KML keys are also not run on Windows.
- No Web Copy LCD action, by scope. Testing it would need headless clipboard
  isolation evidence.
- Android/Web have no hold-to-TURBO.

## Reproduction

```sh
python3 tests/test_alpha_reference.py
python3 -m http.server <port> --bind 127.0.0.1 --directory build/wasm   # own port
python3 tools/test_web_keys_copy.py --url http://127.0.0.1:<port> --screenshots <dir>
python3 tests/android/build_keys_copy_test.py --sdk <sdk> --output /tmp/keys-tests.apk
python3 tests/android/test_keys_copy.py --serial <exclusive emulator> \
  --apk android/app/build/outputs/apk/debug/app-debug.apk --test-apk /tmp/keys-tests.apk --output <new dir>
```
