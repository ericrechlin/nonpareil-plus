# Paused display restoration

Classic calculators (including HP-35) previously restored CPU words into a new
simulator without reconstructing its visible display. A paused Android rotation
therefore preserved the arithmetic result and pause state but showed a blank
screen. Restoring into an already used frontend could instead retain its old
screen. Woodstock's restore handler set scan geometry but did not publish a
frame, exposing the same problem on Woodstock, Spice and HP-10.

The restore-completed handlers now perform exactly one complete display scan
using the existing architecture-specific scan functions. They do not execute
CPU instructions, process keys, advance timers, resume the simulator, or change
serialized registers. Classic preserves its scan positions. Woodstock retains
its existing TWF-dependent geometry setup and preserves the positions established
by that setup. A disabled display emits a blank frame, replacing stale content.
Coconut, Voyager and Cricket already have display refresh handlers and are
unchanged.

`np-paused-display-test` uses each of the 39 prepared stock models. It computes
2 ENTER 3 + (the corresponding algebraic sequence for HP-01/HP-10), pauses,
saves, opens a fresh paused app, and restores without a simulation advance.
It checks exact visible segment/text equality, repeated restore, replacement of
an intentionally stale framebuffer, and preserved pause state. Every serialized
chip word is compared for the affected Classic/Woodstock architectures; their
display-disabled restore path is checked separately. Repeating the restore event
must add no cycles on any model. Fresh restored non-Cricket simulators also have
zero cycles. Cricket's pre-existing cold-start ROM initialization is deliberately
not changed or misrepresented as part of this repair.

This repairs shared display reconstruction, not Android layout or lifecycle
policy. Final release acceptance still requires the actual paused HP-35 rotation
case against the rebuilt APK; host coverage does not substitute for that check.
