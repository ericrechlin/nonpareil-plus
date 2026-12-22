# OFF/ON power switches

> The Off/On switch does not work on the models where the faceplate did not
> originally have it (such as the 35). This should be made functional.
> Probably to avoid accidentally clearing memory (since these are generally
> non-continuous-memory models), it should require an actual slide of the
> switch rather than just clicking one side or the other.

## Which models

The faces made for 0.14 and 0.15 draw an OFF/ON switch on every model whose
calculator has one. Before 0.16, only three were wired: the HP-10, the
HP-25 and the HP-25C. The others were drawn in the ON position and did
nothing. They now all work:

| Core | Models wired in 0.16 |
|---|---|
| Classic | 35 (version 1, version 4 and the later 35), 45 (both), 55, 65, 80 |
| Woodstock family | 21, 22, 27, 29C, 67 |
| Woodstock family | 19C (its adaptive face; one switch OFF / PRGM / RUN, as on the real calculator) |
| Classic | 70 (its adaptive face; OFF / ON on the CTC's `power_off`, as the 80) |
| Woodstock family (Topcat) | 91, 92, 97 (their adaptive faces; OFF / ON on the ACT's `power_off`) |

The faces built on upstream bitmaps (the 70, 19C, 31E to 38C, 91, 92 and 97)
draw no OFF/ON switch, so they have nothing to slide. They get one with their
adaptive faces: the 19C, 70, 91, 92 and 97 have; the
Spice models follow.
The 70's NCD switch 0 is the CTC's `power_off`, as on the 80; its stock skin
declares no switch 0 and stays on. `np-power-switch-test` checks
`70-adaptive`: clicks and jitter are inert, OFF goes dark and stops, ON
clears memory, as on every non-continuous Classic. The 91's, 92's and 97's
switch 0 is the ACT's `power_off`, their stock skins likewise unswitched;
the test checks `91-adaptive`, `92-adaptive` and `97-adaptive` the same way.

**The 19C's one switch.** The real HP-19C has a single slide, OFF / PRGM /
RUN (PRGM printed under it). Its NCD's switch 0 is that slide: OFF sets the
ACT's `power_off`, PRGM and RUN clear it and set the program mode. The stock
skin keeps its own two-position PRGM / RUN (switch 1) and declares no switch
0, so it never sets it and the calculator stays on as before. A power switch
with more than two positions goes, by a slide, to the position nearest the
pointer (`native/app.c`). On a restore it keeps the ON position it was at,
PRGM or RUN. A state saved by the stock skin, or from before the switch
existed, records it at OFF while the calculator was on. It then takes the ON
position whose other flags the restored registers hold, so a state saved in
PRGM comes back in PRGM, not RUN (`np_power_on_position`). Two-position switches behave exactly as before. The 41 series and the Voyagers have an ON
key, not a switch.

## Power switch controls

Drag a power switch across its midpoint, by at least a quarter of its length,
to change its position. Clicking its track leaves the switch in place. If the
faceplate provides a separate ON label target, clicking it turns power on.
Clicking the OFF label leaves the switch in place. The OFF label uses the
arrow cursor. The other slide switches still step when clicked.

| Frontend | How a slide is made |
|---|---|
| Win32 | Drag with the left button across the switch. |
| Web | Drag with the mouse, a pen or a finger. A touch that starts on the switch is not taken for a page gesture. |
| Android | Slide a finger across it. A touch that starts on the switch is pressed at once and is never a page swipe. |

`native/power_switch.h` finds a power switch from the NCD: a switch one of
whose positions sets the CPU's power input. `native/app.c` holds the slide,
using `np_power_switch_at` and `np_pointer_move`.

## What OFF and ON do

OFF darkens the display and stops the CPU. ON is a power-up: the CPU is
reset and the model's own ROM starts. This works as it did for the HP-25
(`hp25c.md`):

- **Woodstock family:** the ACT's `power_off` input. The ROM's power-on
  routine decides what memory survives.
- **Classic:** a new CTC `power_off` input. No Classic model has Continuous
  Memory, so ON also clears every register, and the HP-65's program memory.

Checked across a power cycle (`np-power-switch-test`):
- Every RAM register of the 35, 45, 55, 65, 67, 80, 21, 22, 27, 25 and HP-10
  is filled with a pattern; none of it survives.
- On the 25C, 29C and 19C, all memory survives, and RCL 1 gives the 7 stored
  before. The 29C keeps X in RAM; a power-up finishes a digit entry that was
  left open.

States saved before 0.16 recorded switch 0 at position 0, which is now OFF.
After a restore, the power switch is set from the restored power flag
(`np_power_switch_sync`), so those states open ON as they were saved. A state
saved while OFF opens OFF.

## Tests

`np-power-switch-test` (CTest `power-switch-slide`) runs every wired model
through the frontends' pointer calls:
- clicks and jitter do nothing;
- a slide turns it OFF (dark, no cycles), which a click and a save and
  restore keep;
- a slide turns it ON, with memory cleared or kept as above;
- a state saved before 0.16 opens ON;
- every other switch still steps on a click.

`tools/test_web_power_switch.py` checks the web on the HP-35, with the mouse
and by touch, and the HP-25's PRGM/RUN.

`tools/test_windows_power_switch.ps1` checks Win32 live on the HP-35 and
HP-25: a posted click on either side changes nothing, and a posted drag turns
the display dark and lights it again. It also checks the HP-25's PRGM/RUN switch and the HP-41CX back label. 25/25 on
November 15, 2026.

In `np-power-switch-test`, breaking any one of these was caught:
- clicks toggling;
- no slide distance;
- no restore sync;
- no Classic memory clear;
- a Classic CPU running while OFF;
- a Classic display lit after an OFF restore.
