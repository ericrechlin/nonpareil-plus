# Keyboard and mouse mapping

This design was approved on
November 14, 2026 and it is implemented as described; any
assignment can still be changed (see below). Every choice below comes from one data file,
[`native/keymaps.txt`](../../native/keymaps.txt), so any key can be moved by editing
one line. `tools/keymap.py` turns that file into the table the emulator uses and
checks it against every KML.

## How keys reach the calculator today

- **Core.** `np_key_identity()` in `native/app.c` looks the host key up in the
  KML's `scancode … map` blocks. The host key is a character code (letters
  lowercase) or a named code: Backspace 8, Tab 9, Enter 13, Esc 27, Delete 127,
  F1–F12 0x1001–0x100C, Page Down 0x1100.
- **Win32** sends the `WM_CHAR` character, plus F-keys, Delete and Page Down from
  `WM_KEYDOWN`. Tab and Shift+Tab are shift keys, and holding F12
  runs the calculator at 16×.
- **Web** converts `KeyboardEvent.key` the same way and ignores any key pressed
  with Ctrl, Alt or Meta.
- **Coverage.** The upstream KMLs map digits, arithmetic, ENTER and a handful of
  letters: 26 of the 39 KMLs map `c`, but only a few map S, T or R. Most keys have
  no keyboard equivalent at all. On the HP-41, Tab is the gold shift and Esc is ←.
- **Several keys at once.** Only the HP-41 tracks keys held together (the V41
  scanner, see [keyboard-rollover.md](keyboard-rollover.md)). On every other model,
  a new key replaces the held one, and on Win32 releasing *any* key releases the
  calculator key. So the Voyager self-tests (ON held while × is pressed) cannot be
  entered from the keyboard or the mouse.
- **Web help text** claims the keyboard "follows the model KML scancodes". It
  describes the HP-41 and is wrong for the other models.

## Proposal

### Two schemes, chosen in Settings

**Settings → Keyboard: Semantic / Alphabetic**, on Win32 (Settings dialog) and the
Web (Settings panel). The default is Semantic. Both schemes share these keys:

| Host key | Calculator key |
|---|---|
| 0–9, `.` (and `,` for decimal-comma keypads) | digits and decimal point |
| `+` `-` `*` `/` | + − × ÷ |
| Enter (main and keypad) | ENTER↑ (SAVE↑ on the 80, += on the 10) |
| Backspace | ← (Voyager 11C/15C, 16C BSP, 41); CLx on models without ← |
| Delete | CLx |
| Esc | ON (Voyager, 41) |
| Tab | first shift: f, gold, or the only shift key |
| `` ` `` (backtick, the key left of 1) | second shift: g / blue |
| Shift+Tab | third shift: f⁻¹ on the 65, h on the 67 and 34C |
| A–E / A–F | the keys labelled A–E (11C, 15C, 65, 67, 97; A–B on the 34C) or A–F (16C) |

- **Semantic** gives each remaining key a letter or symbol that names what it does.
  The main ones: S/C/T = SIN/COS/TAN, E = EEX, X = x≷y, R and Space = R/S,
  N = CHS, Q = √x, `^` = yˣ, `\` = 1/x, D = R↓, U = R↑, M and `=` = STO, L = RCL,
  G = GTO, `]`/`[` = SST/BST, `%` = %, Z = Σ+, P = π. Financial models use
  N/I/V/P/F for n, i, PV, PMT, FV.
  - Where a letter is already taken (C and E are label keys on the 11C, 15C, 65, 67
    and 97), the second choice applies: O = COS, K = EEX.
  - Keys with no natural name take a letter from their own legend if one is free
    (HEX = H), and otherwise the next free letter.
- **Alphabetic** gives the keys that are not shared above A, B, C… in reading
  order from the top left. Topcat models do the left keyboard first. After Z it
  continues with `; ' [ ] = \ ,` and then F1–F11.
  A key also keeps whatever Semantic gives it that is not a letter (`^` for
  powers, `\` for 1/x, Space for R/S, `=` for STO, …), and those characters are
  left out of the run after Z.
- The **HP-41** and **HP-01** are alphabetic only: each letter is the key it is
  printed beside, so Semantic and Alphabetic are identical.
  - On the 41, `=` `?` `:` comma and Space are the printed ALPHA characters, and
    F2–F7 stay ON, USER, PRGM, ALPHA, SST, R/S.
  - Change: **Esc becomes ON on the 41**, as on the Voyagers. ← stays on
    Backspace.
- **Old bindings stay.** Every binding from the upstream KMLs that does not
  collide is kept as an extra Semantic key: c = CHS and e = EEX where C and E are
  not taken, and the 12C's n, i, `[`, p, `^`, `\`, `!`, `@` and so on. The ones
  that move are C and E where they are now COS or a label key, `%` on the 55, 70
  and 80 (now the % key), the 12C's `` ` `` (now g), Space (now R/S rather than
  ON) and `]`, the 16C's upper-case B and D (now the hex labels), Esc on the 41,
  and Backspace on the HP-10 (now CE rather than paper advance).
- **Page Down** advances paper on the HP-91, HP-92, HP-95C and HP-97 in both
  schemes. Hold it to feed successive lines. Show Keyboard Mappings labels the
  paper advance button **PgDn**. The HP-10 still uses **^** on its feed key,
  and the HP-19C uses its shifted printer function.
- Letters ignore case, and a key typed with AltGr counts as its character, so
  European layouts reach `@`, `[`, `\` and the rest. Shifts use the *physical*
  Tab and backtick keys (Win32 scan code, Web `KeyboardEvent.code`), so they stay
  in the same place on German, French and other layouts where backtick is a dead
  key.

### Shift keys

**Decision: three shift keys at most, on Tab, backtick and Shift+Tab.**

| Shifts | Models | Tab | `` ` `` | Shift+Tab |
|---|---|---|---|---|
| 0 | 35, 70, 01 | – | – | – |
| 1 | 21 (blue), 22, 31E, 37E, 45, 80, 91, 97, 10, 10C, 41 | the shift key | – | – |
| 2 | 11C, 12C, 15C, 16C, 19C, 25, 27, 29C, 32E, 33C/E, 38C/E, 55, 92 | f | g | – |
| 3 | 65, 67, 34C | f | g | f⁻¹ (65) / h (67, 34C) |

Shift keys follow the original faceplates: the 10C has only f, and
the 34C has three shifts (f, g, h).

Why these keys:

- **The calculator shifts are prefixes, not chords.** You press f and release it,
  then press the next key. So a shift never has to be held with another key, and
  keyboard rollover cannot get in the way. Tab presses the calculator's shift key
  once, as on the real calculator: holding it does not shift each following key,
  and a key pressed while Tab is still down is not read until Tab is let go.
- **Keyboard rollover facts.**
  - A USB keyboard in boot protocol reports up to six ordinary keys at once, and
    reports the eight modifiers (left/right Ctrl, Shift, Alt, Win) as separate bits
    outside that limit.
  - Most membrane and laptop keyboards have no per-key diodes. They guarantee only
    two-key rollover; a third ordinary key can ghost, so the controller blocks it.
  - Modifiers are wired so they combine with any key.
  - So the design never needs more than **two ordinary keys at once** (ON + one
    key for the self-tests). The third shift uses a **modifier** (Shift) on top of
    Tab, which is safe.
- **Tab and backtick** sit at the left edge where the calculator's shift keys are,
  are the same physical keys on ANSI and ISO boards, produce no character the map
  needs, and are what was suggested. Shift+Tab reads as "the other Tab": on the
  65, f⁻¹ is literally the inverse of f.
- **Physical Shift is not the first shift**, because on US layouts typing `+`
  `*` `^` `%` `?` `@` already needs it; Shift only modifies Tab for the third
  shift.
- **Alt is out.** Windows uses Alt alone to open the menu bar and Alt+key for
  menu mnemonics. On European layouts AltGr is Ctrl+Alt and types characters.
- **Ctrl stays with the application.** Ctrl+C copies the display, Ctrl+V pastes,
  and no calculator key uses Ctrl.
- **Speed hold.** Hold **F12** for 16× on Windows and Linux, and
  **Ctrl+Shift+Period** on the Web while the calculator has focus. Ctrl+Tab does
  nothing on Windows and Linux (on the HP-75C it types TAB, as Tab does) and is
  left to the browser on the Web.
- **Web focus.** Tab acts as a shift only while the calculator has focus; on
  the page's buttons and fields it still moves focus. Clicking outside the
  calculator leaves it, so keyboard users are not trapped.

### Behaviour changes (for the release notes)

- **HP-41: Esc is now ON** (it was ←). ← stays on Backspace, and F2 is still ON.
- **Tab is the first calculator shift** on every platform. Hold F12 on
  Windows and Linux, or Ctrl+Shift+Period on the Web, for temporary 16× speed.
- Keys typed quickly may overlap: a new key ends the one before it, and the
  calculator gets each of them once. Real chords stay chords (below).

### Several keys at once

**Core.** Every model gets the held-key table the HP-41 already has. Each physical
source owns its own key: a keyboard key (scan code / `KeyboardEvent.code`), a
mouse button, a touch pointer, or a latch.

- **A press ends the key held before it.** That key goes up in the calculator after
  its shortest hold, and the new one goes down after the usual gap. So every key
  typed reaches the calculator once, in the order of the presses, whichever is let
  go first and however long they overlap. The last key pressed is the one held: it
  shows its name on the HP-41, and it repeats where a key does.
- **Chords** are the exceptions. They are one list in the code (`keys_chord` in
  `native/app.c`):
  - HP-41 and Voyagers: ON with any key, either one first. A Voyager reads "hold ON,
    press ×, release ON" as its self-test. ON with − or ← clears the memory, so a key
    typed quickly after ON is not a chord: the second key has to be let go first, or
    both held 0.15 s after the first went down.
  - HP-75C: SHIFT and CTL with any key, and with every key typed while they are down.
    On a touch screen they latch after half a second like any key, and then hold for
    the next key only.
  - HP-67E on Panamatik's board: f held with a top-row key is A to E.
  - HP-45: CHS with 7 and 8, 4 and 5 or 1 and 2 at the same moment is the stopwatch.
  - A latched key (below) stays down with any key.
- Releasing one physical source never releases a key another source still holds.
  Losing focus releases everything, as today.

**Keyboard.** Hold the keys, for example **hold Esc (ON), press `*`, release Esc**
for the Voyager self-test. That is two ordinary keys, which every keyboard
supports.

**Mouse (Win32 and Web), Emu48-style.**
- A left click presses a key while the button is down.
- A **right click latches** a key down: it is drawn pressed and stays down.
  Right-clicking it again releases it.
- **Dragging off a key** with the left button still down also latches it.
- When the next left-clicked key is released, the latched keys are released
  first and then the clicked key. So "right-click ON, left-click ×" is the
  self-test.

**Touch (Web and Android).** Decided November 14, 2026, so that touch input
does not compete with the swipe between views:
- Each finger holds its own key (multi-touch), on every model rather than only
  the HP-41. Two fingers can hold two keys: hold ON, touch ×, lift ON first.
- **Touch and hold a key for about half a second (500 ms)** to latch it; Android
  confirms with haptic feedback. The next tap on a key releases the latches
  first, then that key. So the self-test on a phone is: long-press ON, then tap ×.
- **HP-41C, CV and CX.** While the calculator is on, only ON latches.
  Hold a function key to see its name. Lift your finger to execute it,
  or wait for NULL and lift to cancel. With the calculator off, you can
  still latch a key before tapping ON.
- Sliding a finger off a key does **not** latch it on touch screens. Horizontal
  swipes belong to the view gestures.

The mouse drag-off latch is only for the mouse (Win32, and the Web when the
pointer is a mouse).

### Help text

The Web help paragraph is replaced by a table generated at run time from the same
data: the current model's keys in reading order, with the host keys for the
selected scheme, and a line on shifts and multi-key input. Win32 gets the same
text under **Help → Keyboard**. Nothing is written by hand, so the help cannot
drift from the map.

### On the keys: Show Keyboard Mappings

**Help → Show Keyboard Mappings** (Windows), **Help → Show keyboard mappings**
(Android) and the Keyboard tab's **Show keyboard mappings on the keys** (Web; there they show while the Keyboard Labels
panel is open)
print on each key of a Default face the computer keys that press it, in a box
like a key of a computer keyboard, over the key's own legends, which stay at
about a third of their opacity (`np_face_apply_keymap`, native/face.c). A key
that two computer keys press shows both side by side when they fit at a
readable size, else the first. The names are `np_keymap_host_cap`'s short forms
("Bksp", "Del", "PgDn", "⇧Tab").

The keys come from `np_key_bindings` (native/app.c). Every computer key that
could press anything (a board overlay's own keys, then the map's keys for the
scheme in reading order, or a skin's KML scancodes) goes through
`host_presses`, the rule `np_key_identity` holds keys by, and is kept for the
key it presses. So the names cannot drift from the input: they follow the
scheme, an overlay's keys, and the keys a board hides (which get none). It is
offered on the Default faces (`<model>-adaptive`) only, is off when a face
opens, and is remembered per model (`HKCU\Software\NonpareilPlus\KeyboardMappings`,
the web's `nonpareil.keymap-labels.<model>`, Android's `keymap-labels/<model>`).
`ctest -R keymap-labels` checks every Default face, the Laitram XQ2 board,
and that a bitmap skin does not offer it.

### Tests

- `tools/keymap.py --check` (CTest): every button in every KML under `nui/` has a
  line in `keymaps.txt`, every key has at least one host key in each scheme, no
  host key selects two calculator keys, and the generated header is current.
- A C host test loads the generated table through the same lookup the frontends
  use, for every model and both schemes.
- A Voyager self-test check: the 15C ON+× and ON+− sequences, held from two
  keyboard sources and from right-click latch plus left click, reach the firmware
  and produce the self-test display and Pr Error.
- Playwright: scheme switch, letters, the three shift keys, a two-key hold, a
  right-click latch, a touch long-press latch, two fingers, a mouse drag-off
  latch, and the generated help text.

## Implementation and validation

- **Data and code.** [`native/keymaps.txt`](../../native/keymaps.txt) →
  `tools/keymap.py --write` → `native/keymap_table.h`, used by
  `native/keymap.c`. `np_key_identity()` looks keys up there; KML `scancode`
  blocks now apply only to user skins whose model has no entry.
- **Core.** Held-key tracking, overlapping keys, `np_pointer_latch()` (right
  click), `np_pointer_move()` (mouse drag-off) and `np_pointer_hold()` (touch
  long-press) are in `native/app.c`.
- **Win32.**
  - Tab, Shift+Tab and the key left of 1 (scan code 0x29, kept out of dead-key
    composition) are the shifts. Hold F12 for 16× speed.
  - Right-click on a key, or dragging the mouse off it, latches it; right-click
    elsewhere still opens the menu.
  - **Settings → Style → Keyboard** chooses the scheme, and **Help → Keyboard…**
    shows the generated help.
  - Help → Keyboard uses the wide-character message box, so x≷y, √x and Σ+
    show correctly.
  - **Windows runtime: 50/50 checks pass**
    (result.json,
    screens,
    script) on `nonpareil.exe`
    SHA-256 `5ee4e460…dc4cf7f2`, through the approved local-copy route. The run
    drives only its own windows, redirects APPDATA and LOCALAPPDATA, and never
    touches the clipboard. Shift for Shift+Tab is set on the calculator's own
    input thread rather than injected globally. It checks:
    - HP-25: Semantic arithmetic, Tab = f (ln), backtick = g (eˣ), X = x≷y.
      Alphabetic D = x≷y, and the setting is remembered after a restart.
    - HP-67: backtick = g, Shift+Tab = h (x≷y).
    - HP-15C: Q gives the same display as clicking √x.
    - Help → Keyboard text and Unicode legends; the Settings Keyboard choice.
    - HP-11C: the self-test from hold Esc + `*` and from right-click ON + click
      ×, with identical results; holding F12 finishes it within 3 s, while at
      normal speed it is still running at 3 s.
- **Web.**
  - The **Keyboard** section under the calculator holds the scheme selector,
    remembered in browser preferences, and the generated help. It replaces the
    old text.
  - The backtick shift uses `KeyboardEvent.code`, AltGr characters are
    accepted, a right click or a mouse drag-off latches, and a 500 ms touch
    long-press follows the touch rules above (touch drags do not latch).
  - Tab is a shift only while the calculator or the page body has focus, and
    only on models with a key on Tab.
- **Android.** Multi-touch works on every model. Haptic feedback confirms
  a touch latch as described above. Swipes move between views.

Tests:

| Test | What it proves |
|---|---|
| `keymap-tables` (CTest) | All 39 KMLs under `nui/` parse; each of their 1,348 buttons (1,032 keys in 30 layouts) has a host key in both schemes through the runtime lookup; no host key selects two keys; upper and lower case agree; F12 is unused; the shift keys sit on Tab, backtick and Shift+Tab; the help has one line per key |
| `keymap-generated` (CTest) | `tools/keymap.py --check`: the header is current and every KML button is in `keymaps.txt` |
| `keymap-selftest-15c`, `-11c` (CTest) | Real firmware. ON+− gives Pr Error from two keyboard sources, a touch long-press and a mouse drag-off. ON+× runs the self-test from two keyboard sources and from a right-click latch plus left click, ending the same as the sequence injected straight into the core. Overlapped typing (1 held while 2 pressed) still enters 12 |
| `kml-commands` (CTest) | The KML scancode engine, now on a user-skin model name |
| `tools/test_web_keymap.py` (Playwright, 41 checks) | Help generated and the old text gone; Show keyboard mappings offered on the Default face, the Tab box on f, following the Alphabetic map, remembered per model and forgotten when off; Q = √x, S = SIN; Tab = f and backtick = g; Alphabetic A = top-left key and remembered; two keys held; ON+− from the keyboard, a right-click latch, a touch long-press, two fingers and a mouse drag-off; a touch drag does not latch; the 11C self-test from the keyboard; Tab on page controls still moves focus |
| `tools/test_web_input.py`, `test_web_keys_copy.py`, `test_web.py` | Existing browser suites: 26, 52 and 146 checks pass. The 41 Esc check now expects ON |

Finding outside this work: in this build the **HP-15C self-test ends in
"Error 9"** (the 11C passes with all 8s). The same happens when the ON+×
sequence is injected straight into the core with `sim_key()`, so it is not an
input problem. The test compares against that core result rather than hiding it.

## Slide switches

A click on a switch steps it to its next position, with one exception. An
OFF/ON power switch moves only when it is slid: drag it with the mouse, a pen
or a finger, across its middle. A click on either side does nothing, so memory
is never cleared by accident ([power switches](power-switch.md)).

## Per-model maps (generated)

These tables are printed by `tools/keymap.py --markdown`. A blank-cap shift key
is shown as f or g by colour; letters in brackets are the labels printed beside a
key.

### HP-35, HP-35 (early)

| Key | Semantic | Alphabetic |
|---|---|---|
| xʸ | ^ | A ^ |
| LOG | G | B |
| LN | B | C |
| eˣ | F | D |
| CLR | R | E |
| √x | Q | F |
| ARC | A | G |
| SIN | S | H |
| COS | C | I |
| TAN | T | J |
| 1/x | \ | K \ |
| x≷y | X | L |
| R↓ | D | M |
| STO | M = | N = |
| RCL | L | O |
| ENTER↑ | Enter | Enter |
| CHS | N | P |
| EEX | E | Q |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| π | P | R |

### HP-45, HP-45 (early)

| Key | Semantic | Alphabetic |
|---|---|---|
| 1/x | \ | A \ |
| LN | A | B |
| eˣ | B | C |
| FIX | F | D |
| f | Tab | Tab |
| x² | @ | E @ |
| →P | P | F |
| SIN | S | G |
| COS | C | H |
| TAN | T | I |
| x≷y | X | J |
| R↓ | D | K |
| STO | M = | L = |
| RCL | L | M |
| % | % | N % |
| ENTER↑ | Enter | Enter |
| CHS | N | O |
| EEX | E | P |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | Q |

### HP-55

| Key | Semantic | Alphabetic |
|---|---|---|
| Σ+ | Z | A |
| yˣ | ^ | B ^ |
| 1/x | \ | C \ |
| % | % | D % |
| BST | [ | E [ |
| ŷ | Y | F |
| x≷y | X | G |
| R↓ | D | H |
| FIX | F | I |
| SST | ] | J ] |
| f | Tab | Tab |
| g | ` | ` |
| STO | M = | K = |
| RCL | L | L |
| GTO | G | M |
| ENTER↑ | Enter | Enter |
| CHS | N C | N |
| EEX | E | O |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| R/S | R Space | P Space |

### HP-65

| Key | Semantic | Alphabetic |
|---|---|---|
| A | A | A |
| B | B | B |
| C | C | C |
| D | D | D |
| E | E | E |
| DSP | S | F |
| GTO | G | G |
| LBL | J | H |
| RTN | T | I |
| SST | ] | J ] |
| f | Tab F | Tab |
| f⁻¹ | Shift+Tab | Shift+Tab |
| STO | M = | K = |
| RCL | L | L |
| g | ` % | ` % |
| ENTER↑ | Enter | Enter |
| CHS | N | M |
| EEX | K | N |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| R/S | R Space | O Space |

### HP-67

| Key | Semantic | Alphabetic |
|---|---|---|
| A | A | A |
| B | B | B |
| C | C | C |
| D | D | D |
| E | E | E |
| Σ+ | Z | F |
| GTO | G | G |
| DSP | S | H |
| (i) | I | I |
| SST | ] | J ] |
| f | Tab | Tab |
| g | ` | ` |
| STO | M = | K = |
| RCL | L | L |
| h | Shift+Tab | Shift+Tab |
| ENTER↑ | Enter | Enter |
| CHS | N | M |
| EEX | K | N |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| R/S | R Space | O Space |

### HP-70

| Key | Semantic | Alphabetic |
|---|---|---|
| n | N | A |
| i | I | B |
| PMT | P | C |
| PV | V | D |
| FV | F | E |
| INT | T | F |
| % | % | G % |
| Δ% | A | H |
| yˣ | ^ | I ^ |
| CLR | L | J |
| x≷y | X | K |
| R↓ | D | L |
| STO | M = | M = |
| K | K | N |
| DSP | S | O |
| ENTER↑ | Enter | Enter |
| CHS | C | P |
| M | E | Q |
| M+ | B | R |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| CLx | Delete Backspace | Delete Backspace |

### HP-80

| Key | Semantic | Alphabetic |
|---|---|---|
| n | N | A |
| i | I | B |
| PMT | P | C |
| PV | V | D |
| FV | F | E |
| f | Tab | Tab |
| % | % | F % |
| TL | T | G |
| SOD | S | H |
| DAY | Y | I |
| x≷y | X | J |
| R↓ | D | K |
| STO | M = | L = |
| yˣ | ^ | M ^ |
| x̄ | A | N |
| SAVE↑ | Enter | Enter |
| RCL | L | O |
| CHS | C E | P |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | Q |

### HP-10

| Key | Semantic | Alphabetic |
|---|---|---|
| ↑ | ^ | ^ |
| M+ | M | A |
| M− | N | B |
| MR | R | C |
| CE | Delete Backspace C | Delete Backspace |
| f | Tab F | Tab |
| % | % | D % |
| ÷ | / | / |
| × | * | * |
| S | S | E |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| T | T | F |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| − | - | - |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| += | + = Enter | + = Enter |
| 0 | 0 | 0 |
| . | . , | . , |

### HP-01

Alphabetic only: the letters printed beside the keys.

| Key | Semantic | Alphabetic |
|---|---|---|
| R | R | R |
| 0 | 0 | 0 |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| 4 | 4 | 4 |
| S | S | S |
| • | . , | . , |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| C | C | C |
| : | : ; | : ; |
| + | + | + |
| − | - | - |
| × | * | * |
| ÷ | / | / |
| = | = Enter | = Enter |
| p (P) | P | P |
| D | D | D |
| / | \ ? | \ ? |
| A | A | A |
| ▲ | ^ | ^ |
| M | M | M |
| % | % | % |
| T | T | T |

### HP-41C, HP-41CV, HP-41CX

Alphabetic only: the letters printed beside the keys. On the HP-41CX DM Style, F8 is also the DISP key.

| Key | Semantic | Alphabetic |
|---|---|---|
| ON | Esc F2 | Esc F2 |
| USER | F3 | F3 |
| PRGM | F4 | F4 |
| ALPHA | F5 | F5 |
| Σ+ (A) | A | A |
| 1/x (B) | B | B |
| √x (C) | C | C |
| LOG (D) | D | D |
| LN (E) | E | E |
| x≷y (F) | F | F |
| R↓ (G) | G | G |
| SIN (H) | H | H |
| COS (I) | I | I |
| TAN (J) | J | J |
| shift | Tab | Tab |
| XEQ (K) | K | K |
| STO (L) | L | L |
| RCL (M) | M | M |
| SST | F6 | F6 |
| ENTER↑ (N) | Enter N | Enter N |
| CHS (O) | O | O |
| EEX (P) | P | P |
| ← | Backspace | Backspace |
| − (Q) | - Q | - Q |
| 7 (R) | 7 R | 7 R |
| 8 (S) | 8 S | 8 S |
| 9 (T) | 9 T | 9 T |
| + (U) | + U | + U |
| 4 (V) | 4 V | 4 V |
| 5 (W) | 5 W | 5 W |
| 6 (X) | 6 X | 6 X |
| × (Y) | * Y ' " | * Y ' " |
| 1 (Z) | 1 Z | 1 Z |
| 2 | 2 = | 2 = |
| 3 | 3 ? | 3 ? |
| ÷ | / : | / : |
| 0 | 0 Space | 0 Space |
| . | . , < > | . , < > |
| R/S | F7 | F7 |

### HP-31E

| Key | Semantic | Alphabetic |
|---|---|---|
| √x | Q | A |
| 1/x | \ | B \ |
| yˣ | ^ | C ^ |
| eˣ | A | D |
| LN | B | E |
| x≷y | X | F |
| R↓ | D | G |
| STO | M = | H = |
| RCL | L | I |
| f | Tab | Tab |
| ENTER↑ | Enter | Enter |
| CHS | N C | J |
| EEX | E | K |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| % | % | L % |

### HP-32E

| Key | Semantic | Alphabetic |
|---|---|---|
| √x | Q | A |
| 1/x | \ | B \ |
| yˣ | ^ | C ^ |
| f | Tab | Tab |
| g | ` | ` |
| x≷y | X | D |
| R↓ | D | E |
| STO | M = | F = |
| RCL | L | G |
| Σ+ | Z | H |
| ENTER↑ | Enter | Enter |
| CHS | N C | I |
| EEX | E | J |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| % | % | K % |

### HP-33C, HP-33E

| Key | Semantic | Alphabetic |
|---|---|---|
| SST | ] | A ] |
| GSB | B | B |
| GTO | G | C |
| f | Tab | Tab |
| g | ` | ` |
| x≷y | X | D |
| R↓ | D | E |
| STO | M = | F = |
| RCL | L | G |
| Σ+ | Z | H |
| ENTER↑ | Enter | Enter |
| CHS | N C | I |
| EEX | E | J |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| R/S | R Space | K Space |

### HP-34C

| Key | Semantic | Alphabetic |
|---|---|---|
| A | A | A |
| B | B | B |
| GSB | J | C |
| f | Tab | Tab |
| g | ` | ` |
| x≷y | X | D |
| GTO | G | E |
| STO | M = | F = |
| RCL | L | G |
| h | Shift+Tab | Shift+Tab |
| ENTER↑ | Enter | Enter |
| CHS | N C | H |
| EEX | E | I |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| R/S | R Space | J Space |

### HP-37E

| Key | Semantic | Alphabetic |
|---|---|---|
| n | N | A |
| i | I | B |
| PV | V [ | C [ |
| PMT | P | D |
| FV | F ] | E ] |
| STO | M = | F = |
| RCL | L | G |
| % | % | H % |
| %T | T | I |
| f | Tab | Tab |
| ENTER↑ | Enter | Enter |
| CHS | C | J |
| x≷y | X | K |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | L |

### HP-38C, HP-38E

| Key | Semantic | Alphabetic |
|---|---|---|
| n | N | A |
| i | I | B |
| PV | V [ | C [ |
| PMT | P | D |
| FV | F ] | E ] |
| STO | M = | F = |
| RCL | L | G |
| % | % | H % |
| f | Tab | Tab |
| g | ` | ` |
| ENTER↑ | Enter | Enter |
| CHS | C | I |
| x≷y | X | J |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| R/S | R Space | K Space |

### HP-19C

| Key | Semantic | Alphabetic |
|---|---|---|
| x≷y | X | A |
| R↓ | D | B |
| GSB | B | C |
| GTO | G | D |
| SST | ] | E ] |
| f | Tab | Tab |
| ENTER↑ | Enter | Enter |
| CHS | N C | F |
| EEX | E | G |
| CLx | Delete Backspace | Delete Backspace |
| g | ` | ` |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| Σ+ | Z | H |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| STO | M = | I = |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| RCL | L | J |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| R/S | R Space | K Space |
| PRTx | P | L |

### HP-21

| Key | Semantic | Alphabetic |
|---|---|---|
| 1/x | \ | A \ |
| SIN | S | B |
| COS | C | C |
| TAN | T | D |
| g | Tab | Tab |
| x≷y | X | E |
| R↓ | D | F |
| eˣ | A | G |
| STO | M = | H = |
| RCL | L | I |
| ENTER↑ | Enter | Enter |
| CHS | N | J |
| EEX | E | K |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| DSP | P | L |

### HP-22

| Key | Semantic | Alphabetic |
|---|---|---|
| n | N | A |
| i | I | B |
| PMT | P | C |
| PV | V | D |
| FV | F | E |
| x≷y | X | F |
| R↓ | D | G |
| STO | M = | H = |
| RCL | L | I |
| f | Tab | Tab |
| ENTER↑ | Enter | Enter |
| CHS | C | J |
| % | % | K % |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | L |

### HP-25, HP-25C

| Key | Semantic | Alphabetic |
|---|---|---|
| SST | ] | A ] |
| BST | [ | B [ |
| GTO | G | C |
| f | Tab | Tab |
| g | ` | ` |
| x≷y | X | D |
| R↓ | D | E |
| STO | M = | F = |
| RCL | L | G |
| Σ+ | Z | H |
| ENTER↑ | Enter | Enter |
| CHS | N C | I |
| EEX | E | J |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| R/S | R Space | K Space |

### HP-29C

| Key | Semantic | Alphabetic |
|---|---|---|
| SST | ] | A ] |
| GSB | B | B |
| GTO | G | C |
| f | Tab | Tab |
| g | ` | ` |
| x≷y | X | D |
| R↓ | D | E |
| STO | M = | F = |
| RCL | L | G |
| Σ+ | Z | H |
| ENTER↑ | Enter | Enter |
| CHS | N C | I |
| EEX | E | J |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| R/S | R Space | K Space |

### HP-27

| Key | Semantic | Alphabetic |
|---|---|---|
| ŷ | Y | A |
| x̄ | A | B |
| % | % | C % |
| f | Tab | Tab |
| g | ` | ` |
| x≷y | X | D |
| R↓ | D | E |
| STO | M = | F = |
| RCL | L | G |
| yˣ | ^ | H ^ |
| ENTER↑ | Enter | Enter |
| CHS | N C | I |
| EEX | E | J |
| CLx | Delete Backspace | Delete Backspace |
| − | - | - |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| + | + | + |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| ÷ | / | / |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | K |

### HP-91

| Key | Semantic | Alphabetic |
|---|---|---|
| Paper-Advance | Page Down | Page Down |
| √x | Q | A |
| x² | @ | B @ |
| yˣ | ^ | C ^ |
| 1/x | \ | D \ |
| SIN | S | E |
| COS | C | F |
| TAN | T | G |
| P→R | R | H |
| % | % | I % |
| %Σ | A | J |
| ŷ | Y | K |
| R→P | B | L |
| eˣ | G | M |
| LN | H | N |
| Σ+ | Z | O |
| f | Tab | Tab |
| x≷y | X | P |
| R↓ | D | Q |
| R↑ | U | R |
| PRINTx | P | S |
| ENTER↑ | Enter | Enter |
| CHS | N | T |
| EEX | E | U |
| ÷ | / | / |
| STO | M = | V = |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| × | * | * |
| RCL | L | W |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| − | - | - |
| CLx | Delete Backspace | Delete Backspace |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| + | + | + |
| 0 | 0 | 0 |
| . | . , | . , |
| FIX | F | X |

### HP-92

| Key | Semantic | Alphabetic |
|---|---|---|
| Paper-Advance | Page Down | Page Down |
| n | N | A |
| i | I | B |
| PV | V | C |
| FV | F | D |
| PMT | P | E |
| AMORT | A | F |
| PRICE | R | G |
| YIELD | E | H |
| CLFIN | G | I |
| SL | S | J |
| SOYD | O | K |
| DB | B | L |
| f | Tab | Tab |
| g | ` | ` |
| ŷ | Y | M |
| %Σ | H | N |
| x≷y | X | O |
| R↓ | D | P |
| R↑ | U | Q |
| PRINTx | T | R |
| ENTER↑ | Enter | Enter |
| CHS | C | S |
| % | % | T % |
| ÷ | / | / |
| STO | M = | U = |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| × | * | * |
| RCL | L | V |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| − | - | - |
| CLx | Delete Backspace | Delete Backspace |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| + | + | + |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | W |

### HP-97

| Key | Semantic | Alphabetic |
|---|---|---|
| Paper-Advance | Page Down | Page Down |
| A | A | A |
| B | B | B |
| C | C | C |
| D | D | D |
| E | E | E |
| f | Tab | Tab |
| LBL | H | F |
| GTO | G | G |
| GSB | J | H |
| RTN | U | I |
| BST | [ | J [ |
| SST | ] | K ] |
| yˣ | ^ | L ^ |
| LN | W | M |
| eˣ | Y | N |
| →P | ; | O |
| STO | M = | P = |
| RCL | L | Q |
| SIN | S | R |
| COS | O | S |
| TAN | T | T |
| →R | ' | U |
| (i) | I | V |
| I | F1 | W |
| R/S | R Space | X Space |
| 1/x | \ | Y \ |
| x² | @ | Z @ |
| √x | Q | ; |
| % | % | ' % |
| Σ+ | Z | F1 |
| FIX | F | F2 |
| SCI | F2 | F3 |
| ENG | F3 | F4 |
| PRINTx | P | F5 |
| ENTER↑ | Enter | Enter |
| CHS | N | F6 |
| EEX | K | F7 |
| ÷ | / | / |
| R↓ | V | F8 |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| × | * | * |
| x≷y | X | F9 |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| − | - | - |
| CLx | Delete Backspace | Delete Backspace |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| + | + | + |
| 0 | 0 | 0 |
| . | . , | . , |
| DSP | F4 | F10 |

### HP-95C

| Key | Semantic | Alphabetic |
|---|---|---|
| Paper-Advance | Page Down | Page Down |
| x≷y | X | E |
| R↓ | V | F |
| R↑ | U | G |
| PRINTx | P | H |
| ENTER↑ | Enter | Enter |
| CHS | N | I |
| EEX | E | J |
| ÷ | / | / |
| A | A | A |
| B | B | B |
| C | C | C |
| D | D | D |
| STO | M = | K = |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| × | * | * |
| √x | Q | L |
| x² | @ | M @ |
| yˣ | ^ | N ^ |
| 1/x | \ | O \ |
| RCL | L | P |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| − | - | - |
| % | % | Q % |
| I | I | R |
| GSB | J | S |
| SST | ] | T ] |
| CLx | Delete Backspace | Delete Backspace |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| + | + | + |
| f | Tab | Tab |
| g | ` | ` |
| GTO | G | U |
| R/S | R Space | V Space |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | W |

### HP-10C

| Key | Semantic | Alphabetic |
|---|---|---|
| √x | Q A | A |
| eˣ | B | B |
| 10ˣ | F | C |
| yˣ | ^ | D ^ |
| 1/x | \ | E \ |
| CHS | N | F |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| ÷ | / | / |
| % | % | G % |
| GTO | G | H |
| SIN | S | I |
| COS | C | J |
| TAN | T | K |
| EEX | E | L |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| R/S | R Space | M Space |
| SST | ] | N ] |
| R↓ | D | O |
| x≷y | X | P |
| CLx | Delete Backspace | Delete Backspace |
| ENTER | Enter | Enter |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| − | - | - |
| ON | Esc | Esc |
| f | Tab | Tab |
| P/R | P | Q |
| STO | M = | R = |
| RCL | L | S |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | T |
| + | + | + |

### HP-11C

| Key | Semantic | Alphabetic |
|---|---|---|
| √x (A) | A Q | A |
| eˣ (B) | B | B |
| 10ˣ (C) | C | C |
| yˣ (D) | D ^ | D ^ |
| 1/x (E) | E \ | E \ |
| CHS | N | F |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| ÷ | / | / |
| SST | ] | G ] |
| GTO | G | H |
| SIN | S | I |
| COS | O | J |
| TAN | T | K |
| EEX | K | L |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| R/S | R Space | M Space |
| GSB | J | N |
| R↓ | V | O |
| x≷y | X | P |
| ← | Backspace | Backspace |
| ENTER | Enter | Enter |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| − | - | - |
| ON | Esc | Esc |
| f | Tab | Tab |
| g | ` | ` |
| STO | M = | Q = |
| RCL | L | R |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | S |
| + | + | + |

### HP-12C

| Key | Semantic | Alphabetic |
|---|---|---|
| n | N | A |
| i | I | B |
| PV | V [ | C [ |
| PMT | P | D |
| FV | F | E |
| CHS | C | F |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| ÷ | / | / |
| yˣ | ^ | G ^ |
| 1/x | \ | H \ |
| %T | T | I |
| Δ% | A | J |
| % | % | K % |
| EEX | E | L |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| R/S | R Space | M Space |
| SST | ] S | N ] |
| R↓ | D | O |
| x≷y | X ; | P ; |
| CLx | Delete Backspace | Delete Backspace |
| ENTER | Enter | Enter |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| − | - | - |
| ON | Esc | Esc |
| f | Tab | Tab |
| g | ` G | ` |
| STO | M = ! | Q = ! |
| RCL | L @ | R @ |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | S |
| + | + | + |

### HP-15C, HP-15C (192)

| Key | Semantic | Alphabetic |
|---|---|---|
| √x (A) | A Q | A |
| eˣ (B) | B | B |
| 10ˣ (C) | C | C |
| yˣ (D) | D ^ | D ^ |
| 1/x (E) | E \ | E \ |
| CHS | N | F |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| ÷ | / | / |
| SST | ] | G ] |
| GTO | G | H |
| SIN | S | I |
| COS | O | J |
| TAN | T | K |
| EEX | K | L |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| R/S | R Space | M Space |
| GSB | J | N |
| R↓ | V | O |
| x≷y | X | P |
| ← | Backspace | Backspace |
| ENTER | Enter | Enter |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| − | - | - |
| ON | Esc | Esc |
| f | Tab | Tab |
| g | ` | ` |
| STO | M = | Q = |
| RCL | L | R |
| 0 | 0 | 0 |
| . | . , | . , |
| Σ+ | Z | S |
| + | + | + |

### HP-16C, HP-16C Extended

| Key | Semantic | Alphabetic |
|---|---|---|
| A | A | A |
| B | B | B |
| C | C | C |
| D | D | D |
| E | E | E |
| F | F | F |
| 7 | 7 | 7 |
| 8 | 8 | 8 |
| 9 | 9 | 9 |
| ÷ | / | / |
| GSB | J | G |
| GTO | G | H |
| HEX | H | I |
| DEC | K | J |
| OCT | O | K |
| BIN | I | L |
| 4 | 4 | 4 |
| 5 | 5 | 5 |
| 6 | 6 | 6 |
| × | * | * |
| R/S | R Space | M Space |
| SST | ] | N ] |
| R↓ | V | O |
| x≷y | X | P |
| BSP | Backspace | Backspace |
| ENTER | Enter | Enter |
| 1 | 1 | 1 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| − | - | - |
| ON | Esc | Esc |
| f | Tab | Tab |
| g | ` | ` |
| STO | M = | Q = |
| RCL | L | R |
| 0 | 0 | 0 |
| . | . , | . , |
| CHS | N | S |
| + | + | + |
