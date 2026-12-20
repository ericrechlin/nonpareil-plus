# Android side pane and debugger

## Availability

**Side pane** is offered on every device now. It stays off for a fresh
install, and the remembered choice (`side-pane`) and shown tool
(`side-pane-tool`) survive restarts. There is no size gate any more: the
splitter's bounds (below) keep both sides usable on a phone-sized window,
so whether the pane fits never depends on the device, only on the window,
and rotation and foldables reflow it.

## Splitter and proportions

Opened, the window splits horizontally: the calculator pager on the left, a
draggable splitter bar, and the pane on the right. The pane's share of the
window depends on the orientation. A portrait-faced calculator
is narrow and gets a wide pane (62% of the window in landscape, 45% in
portrait), a landscape-faced calculator is wide and gets a narrow pane
(30% in landscape). Dragging the splitter sets the pane width live (within
bounds: the pane keeps at least 180 dp and the calculator at least 240 dp)
and remembers the share per device orientation and calculator face
orientation (`side-pane-share/<L|P><P|L>`), so an explicit choice survives
rotation and the defaults stay untouched until the user drags. The share is
clamped to 12–80% of the window whatever the drag does.

While the splitter is dragged the pane follows the
finger and the calculator keeps running, but the calculator draws the raster
it had when the drag began, stretched onto its area the way the face fills
it (`np_face_rect` gives the face's rectangle at the held size and at the
size the area has now); the core used to lay the face out and paint it again
for every pixel of the drag. Mid-drag the face is laid out again only where
the area's shape turns to the model's other face, and lifting the finger
draws one raster at the settled size. Touches map through the stretched
face, so a key pressed beside the drag is the key that was hit, and the
printer paper's font layer is likewise left until the drag settles.

Opening the pane always returns the pager to the calculator page, so the
calculator is the live surface beside the pane: it keeps running, rendering
and taking keys — opening or using the pane never pauses it, replaces it or
resets it. Page swipes are suspended while the pane is open (`flip` is a
no-op), and a touch on the calculator side puts key focus back on the
calculator. Close the pane to use page swipes again.

## Tools

The pane's tab strip hosts one tool at a time:

* **Back Label** (models with a drawn back; View › Back label in the
  menu) — the same vector, zoomable BackZoomView the pager's back page
  shows, rebuilt for the pane's own shape.
* **HP-41 Modules** (HP-41s) — the same view as the
  HP-41 modules dialog, its four ports in one column for the pane's width.
  In the tab order, and so in the swipe pages, it comes right before
  Program Memory. Each port's drop-down rests on "Choose…" until a module is
  picked, whether the port is empty or occupied.
* **Debugger** — the same screen as the pager's debugger page, with the four tabs described below, one DebugScreen instance per surface.
* **Card Library** (card calculators) — the pac list filtered to the
  calculator, then a pac's card sides; Load, label editing and export use
  the shared details dialog.
* **Program Library** (models with listings) — the book list, then a book's
  programs; loading asks the shared CLEAR PRGM question. A program the
  calculator cannot hold now is listed with what it needs ("Needs 94 more
  bytes"), and tapping it shows the reason, as in the
  dialog; the list is read again after every load.
* **Programs** (models with a program-memory editor) — shares its
  draft with the dialog. The dialog fills the window, with Close at its foot
  whether the listing is empty or long.

With the pane open, the tools' menu items select the pane's tab instead of
flipping the pager or opening a dialog; closed, or when a tool does not
apply, the items behave exactly as before. A calculator or skin switch
rebuilds the pane with the remembered tool, or the first available one.

## Debugger tabs

The debugger screen — the pager's page and the side-pane tool, one
DebugScreen per surface — has four nested tabs in this order:

1. **Registers** — the pretty, editable register editor, plus the
   "Show raw register report" toggle that expands the raw register report
   beneath it.
2. **Debugging** — the pause/step/breakpoint/refresh button row, a Step
   multiple instructions field and button, and the instruction-trace
   options with Start and Stop/export.
3. **Disassembly** — the live disassembly with the mnemonic-dialect
   chooser.
4. **RAM** — the RAM and HP-41 stack report.

Tab contents are built once and kept, so register drafts, the step count,
the trace options and the dialect survive tab switches. The duplicate
surfaces are gone: the top-level Registers pane tool and the Debug menu's
Registers, Disassembly listing, RAM and HP-41 stack, Step multiple
instructions and Instruction trace entries were removed once their
replacements were reachable, and **Show debugger** moved from View into the
Debug section.

**Legibility.** The window theme is Material Light
whether the system is in day or night mode, so a control left to the theme's
default text colour was black on the debugger's dark chrome. The Step
multiple instructions field and the Instruction trace options take the
chrome's ink explicitly, the colour of the reports (`#dee4e8` on `#181818`,
13.8:1), on the page and in the pane.

**The register editor's host.** The register editor is
one content view, shown by whichever surface shows the Registers tab: the
pager's page or the side pane's Debugger tool. The surface that selects the
tab takes it — selecting the tab again counts, and so does opening the page
— so after the pane's debugger showed the registers and the pane was
disabled, the standalone Registers tab shows them again (it used to stay
empty until the calculator changed).

**The way back.** The page ends with a **Show
calculator** button, the drawer item's command, and the system Back button
leaves the debugger (and the back label) for the calculator instead of
closing the app. The pane's tool has the calculator beside it and adds no
button. On the page the tab strip and the button row begin right of the
overlaid menu button, which used to cover the start of the Registers tab and
the corner of the Pause button.

## Menus

**Variant** is under Calculator, just below Select skin.

**View** holds actions only: Show calculator, Back label, Virtual keyboard,
Rotate orientation and **Settings…**. Settings is one full-screen page. Its
first group is for the open calculator (Emulation speed, Overlay,
Compact mode, Magnify display, Keep default proportions, Lock orientation and
the HP-75C's Large Screen settings), its second for all calculators (Haptic
feedback on keys, Allow Beep, Disable pinch to zoom, Full screen, Side pane
and Hide overflow menu link). A setting that does not apply is left out.

**Edit › Reset...** holds Soft reset... (the former Reset, with its "Reset
calculator?" safeguard) and Factory reset...

**Pause** moved from Edit to Debug. The drawer expands submenus in place
(it has no popup stack), and its scroll position survives the in-place
expansion.

## Tests

`tools/test_android_tablet.py` (installed APK, isolated emulator)
exercises both presentations: on a phone window the Side pane item is
offered in both orientations, opens bounded beside a live calculator, and
closing restores the pager navigation; on a tablet window it checks the
default share, the four debugger tabs and their order, the live Registers
editor, the Program Library as a long scrolling pane that drills into a
book and back, the Card Library pane after a model switch to the
HP-67, rotation keeping the pane open and the calculator live, the splitter
drag and its remembered share, the consolidated menus and the Soft reset
safeguard. Calculator liveness is asserted through the rendered pixels
(`calc_changes`), since the emulator's hierarchy dump is unreliable under
load.

`tests/android/Issue15Test.java` (`tests/android/test_issue15_android.py`,
installed APK, isolated emulator; `--window phone` resizes a tablet AVD to a
411×914 dp window for the run) covers the Android side pane and debugger: the Debugging
tab's text contrast on both surfaces, the Registers tab after the pane's
debugger was disabled, the Show calculator button and the system Back button,
the Back label wording, the Program Memory dialog empty and with a program,
and the splitter drag — two bounded drags while the calculator takes a keyed
sequence beside them, recording each frame's timings and each draw's bitmap
and raster size, so the held raster and the single raster at the settled
size are asserted and the drag can be measured before and after. With
`--capture` the run records every failed check instead of stopping at the
first, which is how the baseline's failures were taken.
