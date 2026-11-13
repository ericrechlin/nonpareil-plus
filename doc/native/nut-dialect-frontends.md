# Nut dialect frontend acceptance — 2026-11-13

This tests the frontend selectors against the source-audited core change
`72427a5d88dfd64551fb58c564a05b7282a2fbb6`. Source authority and vocabulary
limits remain documented in [the Nut audit](nut-dialect-audit.md).

Every test opens a fresh representative HP-41CV or HP-16C, pauses it, and
positions PC at a fixed **stock bank-zero ROM word**. It checks that the
listing's PC, raw opcode and exact mnemonic all match. ROM is never patched,
and the forced PC is never executed. These are decoder fixtures, not claims
that every selected word lies on a normally executed firmware path.

| Word | 41CV address | 16C address | HP factory/VASM | Jacobs/De Arras | ZENCODE/ZENROM | Extra Nonpareil |
|---|---|---|---|---|---|---|
| `330` | `0094` | `00AC` | `CXISA` | `FETCHS&X` | `RDROM` | `cxisa` |
| `1A0` | `0233` | `0383` | `CLRABC` | `A=B=C=0` | `ABC=0` | `clr abc` |
| `284` | `000A` | `0091` | `S7=0` | `CLRF 7` | `CF 7` | `s=0 7` |
| `030` | `0BD0` | `034B` | 41CV: `ROMBLK`; 16C: `disp blink` | same model distinction | same model distinction | 41CV: `romblk`; 16C: `disp blink` |

All numbers in the table are hexadecimal. HP-41's `ROMBLK` interpretation is
the optional HEPAX extension vocabulary; this does not claim HEPAX hardware is
installed or that a bare HP-41 executes that operation.

## Actual frontend paths

- **Web:** Playwright `select_option` fires the production DOM `#dialect`
  control. Assertions read the rendered `#disassembly` text, not a decoder
  function directly. Test setup uses the existing state API to position a
  paused snapshot; it never calls the dialect API directly.
- **Android:** taps open the real Mnemonics spinner and select each displayed
  description. Assertions read the debugger TextView via UIAutomator.
  Save/Restore menu actions load paused PC fixtures; original application
  state files, preferences and device rotation settings are restored.
- **Windows:** a separate actual Win32 process receives the existing dialect
  menu commands. The actual menu item's checked state and displayed disassembly
  window text are asserted. The register editor's combo, edit and Set Register
  button establish the paused PC. This is Win32 control-message automation,
  not physical mouse clicks on the menu and not a native decoder-only test.
  Only the test's own process and temporary copied calculator files are used.

Each frontend executes **32 selections**: two models, four stock words, four
dialects. These 96 frontend cases supplement, rather than replace, the core's
ten-model source fixtures. They do not establish exhaustive historical
vocabulary coverage or acceptance on every frontend/model combination.

## Reproduction

Build the corresponding frontend from the audited core and prepare its
calculator assets first. Android requires an installed matching debug APK,
an initialized app profile, and exclusive ownership of the specified device.

```sh
python3 tools/test_web_nut_dialects.py --build build/wasm \
  --models android/app/src/main/assets/calculators --output /tmp/nut-web
python3 tools/test_android_nut_dialects.py --serial emulator-5580 \
  --hierarchy-jar /tmp/np-fastdump/reproducible.jar --output /tmp/nut-android
```

The web runner creates a fresh Chromium context and its own ephemeral localhost
server, closing both afterward. Its build directory must expose the prepared
`calculators/` assets. Build the Android hierarchy helper using
`tools/build_android_hierarchy.py` when not already available.

On the Windows host:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/test_windows_nut_dialects.ps1 `
  -BuildDirectory build\win-dialect `
  -ModelsDirectory android\app\src\main\assets\calculators
```

The scripts write per-case output and `rows.json`. Android/browser also save
screenshots. Numeric and mnemonic assertions never use screenshot OCR.

## Executed results

All three isolated runs exited zero: **32/32 browser, 32/32 Windows,
32/32 Android**. Android's nine original state/preference files were compared
byte-for-byte after restoration; its rotation settings were restored and the
app left stopped. Logs: `/tmp/np-dialect-web-ui.log`,
`/tmp/np-dialect-windows-ui.log`, `/tmp/np-dialect-android-ui.log`.

Test artifact SHA-256 (isolated builds; not a claim about a later combined release):

- Android APK: `a101af676c8a2c69d4964486cbb2ba500c981f85445d00b69b7838e418f94503`
- Windows executable: `ddc6a1c45c0a5a799dc6525efe45b5838db55840bda80d729bc984809746d558`
- Browser WASM: `1875015549b26e8f2c68873a8136b2e8d0b6ea23189f7c038896924e1136f4d4`
