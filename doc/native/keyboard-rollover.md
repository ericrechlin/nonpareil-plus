# HP-41 keyboard rollover

This is what the scanner does with keys that are down together. From the
keyboard, the mouse and the touch screen only ON with another key and latched
keys are: any other press ends the key held before it, so that quick typing loses
nothing (see [keyboard-mapping.md](keyboard-mapping.md), "Several keys at once").

Coconut (HP-41C/CV/CX) tracks physical held keys separately from its latched Nut
keyboard register. Pressing B while A remains down retains A's latch. After A
is released, firmware CLRKEY/?KEY scanning exposes a no-key interval and then
the remaining held key. Releasing B before A can discard B; this is rollover,
not a queue of every press or simultaneous execution of calculator functions.

The scanner follows V41 R9O `HP41Keyboard.cpp` SetKeyDown/SetKeyUp and
`HP41Kernel.cpp` Subclass2/3: three CLRKEY instructions minimum, the source's
column-contention check, and selection of the lowest remaining hardware code.
Voyager and other architectures retain their existing input/debounce behavior.
HP-41 input events do not advance CPU cycles artificially. Paused emulation
stays paused; its physical keys may change while the latched scanner waits.

Windows releases the source identified by the physical scan code, including
the extended-key bit. Android uses stable physical key identities and touch
pointer IDs. Two host sources mapped to one calculator key share ownership;
releasing one does not release the other. Focus loss and cancellation release
input. Display gestures retain their existing pager behavior.

Snapshots expose the held-key table and scanner minimum through register
metadata. Frontend save releases physical input; successful reconfiguration
also clears all restored physical owners, including keys absent from the skin,
while preserving the architectural latch for firmware to process. Legacy
Nonpareil cycle-debounce states resume through the release transition. No host
pointer IDs or keyboard ownership are persisted.

Validation: `np-rollover-test` exercises scanner transitions, shared ownership,
pointer IDs, no injected cycles, stock firmware overlapping digit entry and
arithmetic, and snapshot continuation. `tools/test_v41_rollover.py` extracts the
actual locally supplied V41 R9O routines into a temporary reference harness and
compares 26 transition checkpoints; no V41 source is vendored by this script.
This is focused keyboard validation, not complete hardware conformance.

## Recorded validation

The isolated implementation passed 17 targeted sanitizer tests, including all
three HP-41 models and representative Voyager/Woodstock regression cases.
The Windows executable and test built with MinGW; actual Windows GUI input
produced X=2 for reverse release and X=23 for forward rollover with a repeated
first-key event and an unrelated key-up. (These runs, here and on Android, are
from before a press ended the key held before it: reverse release gives 23 now.)

The Android APK compiled for ARM64 and x86_64. Emulator acceptance used real
injected physical KeyEvents and multi-pointer MotionEvents, checking native X
registers rather than OCR: reverse release gave 2, forward overlap gave 23,
auto-repeat/unrelated release preserved 23, two-finger overlap and cancel followed
by a fresh key gave 23, held-key Home/resume gave 23, and 15C arithmetic gave 5.
The helper asserts calculator focus; the runner waits for asset preparation.
No physical Android device was tested. The runner restored the original APK,
snapshots, preferences and rotation, independently checked byte-for-byte.

Build the opt-in Android helper with `tools/build_android_rollover.py`, then run
`tools/test_android_rollover.py --help` for the required APK/helper/serial paths.
The runner requires exclusive device UI ownership. Windows UI acceptance is
`tools/test_win_rollover.ps1`, staged beside `nonpareil.exe` and prepared `41cv/`
assets; it opens and closes only its own process.

Browser acceptance is `tools/test_web_input.py`. Chromium key events and CDP
multi-touch events verify forward/reverse release, unrelated releases/repeat,
keypad aliases, mixed touch/keyboard ownership, cancellation, no paused CPU
advance, and actual browser focus loss (with automation focus emulation disabled).
The same test checks Voyager arithmetic. No physical browser input hardware was
tested. The browser maps arbitrary pointer IDs into 32 native slots and uses
`KeyboardEvent.code` as the stable keyboard owner across modifier changes.
