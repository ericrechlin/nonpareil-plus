# Android changes for 0.14

Each was checked on the Android emulator by `tests/android/Android014Test.java`.

## 1. Paused notice

Pressing a calculator key while the emulator is paused shows a toast: "The
calculator is paused. Open the menu and tap Pause to resume." It does not take
focus or need dismissing, and it is not repeated more often than every 2.5
seconds while you keep pressing. The key press itself is ignored, exactly as
before. Touches on keys and hardware-keyboard keys the model uses both count;
a keyboard key the model does not use, a switch, or a touch on the faceplate
does not. The words, the key tests and the timing are the ones Win32 uses
(`native/pause_notice.h`, `np_point_on_key`, `np_host_key_mapped`).

## 21. No title bar; drawer menu

The title bar is gone; the calculator uses the whole screen below the status
bar. The menu opens two ways:

- Swipe in from the left edge, as in Emu48Android. The drawer follows your
  finger; it opens when you have taken it a fifth of its width across, or with
  a quick flick of 32 dp. Drag it back or tap outside it to close it. Back and the Menu key
  also close it. Its header names the calculator, "Nonpareil - HP-16C", with
  the skin underneath.
- Tap the round ⋮ button overlaid at the top right. It opens the same menu with
  the sections (Calculator, Edit, View, Cards and printer, Debug, HP-41,
  Peripherals) as submenus, like the Win32 menu bar.

Where a bitmap skin leaves room, the calculator is placed just below the ⋮
button so the button never covers the display.

A swipe to the right opens the menu when it starts in the left strip of the
calculator: the first 32 dp (or as wide as the system's own edge gesture, if
that is wider), and 24 dp more where Android's Back gesture does not reach. The
menu starts to follow the finger after 24 dp (36 dp right after a key), when the
drag is mostly to the right. A finger that starts off the keys and switches may
rest as long as it likes before it swipes. A key in this strip is passed on to
the calculator after 80 ms, or when the finger lifts or moves up, down or left,
whichever comes first, and presses when the keys in the other columns do (100
ms after the touch); a finger that is already moving to the right is given
up to half a second to become a menu swipe. A swipe that begins after the key
was passed on is a key press and does not open the menu. On a tool page a
finger that stays put is passed on after half a second. A drag that is mostly up or down, or to the left, is not the menu. A
touch on a key that does not go that far is a key press, as before (a tap
presses when you lift your finger).

On phones with gesture navigation Android takes a swipe that starts in its own
edge strip, about 30 dp, as Back, except in a 200 dp band of the left edge that
the app keeps for the menu. The band sits where a thumb is, about 60% of the
way down. While the calculator is zoomed the strip is the narrow one, so
dragging the zoomed face is unchanged.

## 22. Swiping across the calculator

A horizontal swipe anywhere on the calculator now changes the view: on the
keys, the display, the faceplate around the keys and the margins. Left shows
the back label (on models that have one) and then the debugger; right goes
back. A swipe that starts on a key does not press that key.

A finger must travel 32 dp sideways, and at least twice as far sideways as up
or down, before anything moves. Within half a second of the last key it must
travel 48 dp. The page then follows the finger from there without jumping. The
same distances apply to panning a zoomed calculator.

Anything short of that is a key press. The key is pressed when you lift your
finger, when the finger has stayed down for a tenth of a second, when it slides
up or down, or when a second finger touches another key. A finger that is
already moving sideways gets another 150 ms to finish its swipe. A key pressed
at the moment you lift your finger is still held for as long as your finger was
down, so quick taps register on every model, including the HP-41 and the
Voyagers, which read held keys directly. Holding a key, typing quickly and
pressing two keys together work as before.

### Zooming

Unless **Disable pinch to zoom** is checked, two gestures zoom the calculator:

- **Double-tap and slide.** Tap once, touch the same place again right away and
  slide down to zoom in or up to zoom out. Zooming starts after 48 dp.
- **Pinch.** Move two fingers apart or together. Zooming starts when the
  distance between them has changed by 64 dp if both started on keys, or 48 dp
  otherwise, with both fingers moving. With one finger held still, the other
  must move 96 dp.

With **Disable pinch to zoom** checked, neither gesture interrupts typing.

The [keyboard mapping](keyboard-mapping.md) describes how the gestures work together: touching and
holding a key for half a second latches it (with a buzz), and two fingers hold
two keys. On the 15C, long-press ON and then tap × runs the self-test, and
holding ON while touching − clears memory ("Pr Error"), both from the
calculator switched off as the Owner's Handbook describes.
The test for "on a key or switch" is shared with the press itself
(`np_control_at`, which is `np_point_on_key` plus the switches).

## 23. Registers view and model-specific menus

**Registers** (Debug menu) opens a full-screen view laid out like the Win32
Registers window: one row per register with its name, its hexadecimal value
and the decoded value. Groups of registers are ruled off, a value that has just
changed is highlighted, rows alternate in shade for reading across, and long
names wrap. Edit a value in place: the row turns blue, shows the live value
beside your edit and offers Apply (or press Done on the keyboard). Filter, Copy
all, Apply all and Discard are in the header. Everything the editor already
validated (stale configurations, HEPAX relocation, rotation) is unchanged.
**Disassembly listing** shows the listing on its own, and **RAM** (HP-41: **RAM
and HP-41 stack**) shows memory.

The menu shows only what applies to the calculator, following Win32's
`menu_capable()`: HP-41 items only on a 41; the Application Pac Library, card items and
Original card art only on the HP-65, 67 and 97; printer items only on printing
models; HP-IL, infrared and 82143A items only when that hardware is plugged
in. In addition, "Keep Time module running while closed" appears only when a
Time module is present (41CX), Show back label only on models with a back
label, and the View section lists only the pages you are not on. Sections with
nothing left in them are hidden.

### HP-41 modules and the card reader

**HP-41 modules** (HP-41 menu) is the same window as Win32's Tools → HP-41
Modules, built on the shared port rules (`native/hp41_ports.c`). The four
ports are laid out as on top of the calculator, 1 and 2 above 3 and 4. Each
shows its module or Empty; a list of the bundled standard modules that this
port accepts on this model, plus "From file…"; Load (Replace when the port is
in use), Remove, and Move to… another port (the two modules swap when it is in
use). A module the rules do not allow is refused with the reason before
anything is asked, for example "The 82104A Card Reader fits only in port 4.",
"The HP-41CV has full memory built in: it takes no 82106A or 82170A memory
module." or the 82106A order rule (port 1 first, removed from the highest
port), and nothing changes. The separate "Load HP-41 module" item, with its
three choices, is gone.

Since 0.16 a module change keeps calculator memory as on a real HP-41
([hp41-module-memory.md](hp41-module-memory.md)): the calculator is turned off
for the change and on again, and only what the module itself held is lost.
Replace, Remove and Move always ask first, and a Load into an empty port asks
when something would be lost. The question says exactly what, in the core's
words shared with Win32, for example "Data registers R17 to R80, held by the
82106A in port 1, are lost: SIZE becomes 017. Programs and the other
registers are kept." or "Nothing in memory is lost.". When a saved state or
V41 file from an earlier version has its modules re-placed to keep their
memory addresses, Restore state, opening the calculator and V41 import say
so.

With the 82104A Card Reader in port 4, the window and the HP-41 menu offer
**Read card** and **Write card** for program cards: Read card adds the program
in a card dump (.raw) to program memory; Write card saves a program as a card
dump, asking which program when there are several. Data and status cards and
the card reader's own functions are not emulated, as on Win32 and in V41.

### HP-41 back labels

As on Win32, the gold SHIFT key on the 41CV and 41CX back labels is lettered
in dark ink (it was gold on gold), and the 41C has its own label, titled
"hp 41c", citing the HP-41C Owner's Handbook and Programming Guide
(00041-90001 Rev. C, March 1980, p. 19) instead of showing the 41CV's.

## 24. Application Pac Library

**Application Pac Library** (Cards and printer menu, HP-65/67/97) lists the pacs by
their names, for example "HP-65 Aviation Pac 1 · 31 card sides", using the
same pac catalog (`pacs/<collection>/manifest.xml`) as Win32 and the web. A
pac that is spread over several collections, such as HP-65 Electrical
Engineering Pac 1 (41 sides in three collections), appears once. The list
shows the pacs for the current calculator; tick "Show pacs for all card
calculators" to see the others. Choosing a pac lists its cards with their key
labels; choosing a card offers Load, Edit A–E labels and Export manifest as
before. **All cards** still opens the single list of every card.

## Program listings

Open **Program Memory**, choose **Import…**, then tap **Apply** to load a
listing. See the [Program Memory guide](program-memory.md) for what Apply replaces.

## Copy shortcuts

As on Win32, Ctrl alone no longer copies. With a keyboard: **Ctrl+C** copies
the display as a value (the display text when it holds no value),
**Ctrl+Shift+C** the display text, and **Ctrl+Alt+C** a picture of the display
(paste it into any app that takes images). The Edit menu has the same three
copies for touch use. Details: [v41-keys-copy.md](v41-keys-copy.md).

## 27. Launcher name and icon

The app is called "Nonpareil" in the launcher. Its icon is an adaptive icon:
the default HP-35 skin, rendered by the emulator core exactly as the Win32
executable icon is (`np-make-icon --android`), on a warm grey background, kept
inside the safe zone so every launcher mask shape shows the whole calculator.
The `icon-raster` test regenerates all five density layers and checks they
match the committed images.
