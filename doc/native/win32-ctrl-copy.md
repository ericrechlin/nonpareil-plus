# Win32 keyboard copy shortcuts

**Edit menu**

| Item | Shortcut |
|---|---|
| Copy Display as Value | `Ctrl+C` |
| Copy Display as Text (visible digits) | `Ctrl+Shift+C` |
| Copy Display as Image (rendered calculator) | `Ctrl+Alt+C` |
| Paste as entry into X | `Ctrl+V` |

Until 0.15 the Win32 frontend also copied the display text on **Ctrl alone**,
after V41 R9O Help "KEYS" (*CTRL copies the LCD*). It was
dropped as a shortcut. Ctrl alone now does nothing on Win32. The Nonpareil
keymap uses no Ctrl keys, so none of these chords takes a calculator key.

## Rule

- A shortcut fires once, on C's first `WM_KEYDOWN`/`WM_SYSKEYDOWN` (with
  Ctrl+Alt Windows sends the latter). C auto-repeat (`lParam` bit 30) and the
  resulting `WM_CHAR 0x03` never reach the calculator.
- Ctrl must be down and the Windows key up. Shift selects text, left Alt
  selects image; Shift and Alt together copy nothing.
- **AltGr** is Ctrl plus *right* Alt, so right Alt never counts: AltGr+C on
  a European layout types its character and copies nothing.
- Ctrl+V is Paste as entry into X. It enters a pasted number. A number still being keyed in is ended first and stays in Y. The HP-01 has no stack and asks you to finish or clear it. On the HP-75C it types one line into the editor. Press RETURN to submit the line.

The decision is the pure function `np_cc_chord` in
`native/win32_ctrl_copy.h`. It has no Windows API. `np_copy_display_text`
takes an **injected writer**. Win32 passes its clipboard writer, and tests
pass a capture, so no test touches a clipboard.

## Tests

- `win32-ctrl-copy` (`tests/win32_ctrl_copy.c`, host, real HP-41CX ROM showing
  `42`): replays [`tests/fixtures/win32-copy-cases.txt`](../../tests/fixtures/win32-copy-cases.txt)
  (20 cases: each chord, its auto-repeat, Ctrl alone with either Ctrl key,
  AltGr+C, Windows key, Shift+Alt, Ctrl+V and plain C) with simulated
  `GetKeyState`, and counts value, text and image copies through capture
  writers. Each text copy carries the exact display bytes. It also checks
  `np_cc_chord` directly.
- `win32-ux-policy`: the Edit menu shows exactly these four shortcuts and no
  "Ctrl alone".
- `ctrl-copy-shared-cases` keeps the Android and web case table
  ([`tests/fixtures/ctrl-copy-cases.txt`](../../tests/fixtures/ctrl-copy-cases.txt))
  equal to `tests/android/KeysCopyGateTest.java`. Android follows the same rule
  (Ctrl+C value, Ctrl+Shift+C text, Ctrl+Alt+C image; nothing on Ctrl alone);
  the browser still copies on Ctrl alone.
- Windows runtime ([`tools/windows-runtime/test_windows_menus_and_names.ps1`](../../tools/windows-runtime/test_windows_menus_and_names.ps1)):
  the shipped executable's Edit menu reads `Ctrl+Shift+C` and `Ctrl+Alt+C`.

## Pending

A live keyboard check is deferred with the other live clipboard tests: copying
writes the clipboard, which the test rules keep off the user's desktop.
