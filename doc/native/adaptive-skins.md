# Adaptive skins (every model)

Optional skins for the Voyager calculators that fit any window or screen
shape. Drag the window wider and the keys and the gaps between them get
wider. Make it taller and they get taller. The printed legends and the LCD
digits keep their proportions, so text is never squashed or stretched.

| Calculator | Skin name |
| --- | --- |
| HP-10C | 10C |
| HP-11C | 11C |
| HP-12C | 12C |
| HP-15C | 15C |
| 15C Extended Memory | 15C Extended Memory, the 15C face |
| HP-16C | 16C |
| 16C Extended Memory | 16C Extended Memory, the 16C face |
| HP-35 | 35: the later HP-35 (version 4) |
| HP-45, 55, 80 | 45, 55, 80 |
| 35 / 45 early microcode | choose via File → Firmware on the HP-35 or HP-45 |
| HP-21, 22, 25, 25C, 27, 29C | 21, 22, 25, 25C, 27, 29C |
| HP-70 | 70: on the Classic template, OFF / ON by a slide |
| HP-91, 92, 97 | 91, 92, 97: one Topcat case; the printer prints into the face; OFF / ON by a slide; the 97's card band |
| HP-19C | 19C: its printer prints into the face; OFF / PRGM / RUN by a slide |
| HP-41C, 41CV, 41CX | 41C, 41CV, 41CX |
| HP-01 | 01 |
| 01 patent microcode | choose via File → Firmware on the HP-01 ([hp01-sources.md](hp01-sources.md)); the prototype's C is the skin's C, its a key the skin's % |


## Appearance variants

Some models have more than one look: the HP-35's four versions (v1, the
"red dot"; v2, like v1 without the dot; v3, which adds the "35" nameplate;
and v4, the standard one), the silver HP-01 beside the gold one, and the
HP-41 "blanknut" with reduced key legends. A variant is a face of the same
model — the ROM, memory and saved state are the calculator's, only the
faceplate changes — chosen like a skin and remembered per model:

| Platform | Where |
| --- | --- |
| Windows | **File → Variant**: the model's appearance list, the running one checked |
| Android | Menu → **Variant** |
| Web | the **variant select** beside the skin menu |

The variants are staged as `calculators/<model>-<variant>/` from the model's
folder in `pacs/adaptive/faces/` (`tools/prepare_models.py` lists them in
models.json `appearance_variants`). The early *microcode* is
separate: a firmware choice, independent of the face.

The skin title identifies the calculator. The folders keep
their exact names (`calculators/<model>-adaptive/`), as scripts and the command
line use them.

The switches of the Classics and Woodstocks work (OFF/ON by a slide). Each model's normal skin is unchanged, and calculator
state carries over between the two skins either way.

## How to choose one

| Platform | Where |
| --- | --- |
| Windows | **File → Choose Calculator → <name>**, listed right after the model, or File → Select skin… and pick `calculators\<model>-adaptive\<model>.kml` |
| Android | Menu → **Select skin → <name>**; the screen may then be rotated either way |
| Web | Choose the model, then the skin menu next to it: **skin: <name>** |

On Windows the window can then be resized to any shape. On the web, drag the
corner handle of the calculator (or use the 1×/2×/3× presets). On Android it
fills the screen in either orientation. Beyond very wide or very tall shapes
(more than about twice the normal proportions) the face stops stretching and
leaves bars, rather than distorting.

**Keeping the proportions on Windows.** Free stretch is
the default. To keep the face's natural proportions instead:
- **hold Ctrl** while dragging an edge or corner. The other side then follows,
  as it does for a bitmap skin;
- or turn on **View → Keep Proportions (adaptive faces; hold Ctrl to switch)**.
  Every drag then keeps the proportions, and Ctrl held during a drag gives the
  free stretch instead. Turning it on brings a stretched face back to its
  natural proportions, at the smaller of its current scales.

The setting is remembered for all adaptive faces (the `KeepProportions` value
under `HKCU\Software\NonpareilPlus`). It is greyed for bitmap skins, which
always keep their aspect.

## What it is

The face is drawn by the emulator itself at the exact size of the window, not
scaled from a picture, so it stays sharp at any size and on high-resolution
screens. Taps and clicks hit the keys exactly. The art is drawn, not a
photograph. Each model's keyboard, its gold and blue legends and its bracket
headings (CLEAR, BOND, SHOW, ...) follow the keyboard figure in that model's
HP *Owner's Handbook*, and the tests compare every legend with a separate,
independent transcription of the figure. The 12C keeps its gold band. The
faces' text is TeX Gyre Heros, a Helvetica-like open font (GUST Font
License, in `LICENSES/`), and their symbols are Eric Rechlin's keycap glyphs.

Parts of the HP-35's earlier versions were measured on a photograph of a
version 1 calculator, [HP-35 Red Dot](https://commons.wikimedia.org/wiki/File:HP-35_Red_Dot.jpg)
by Mister rf (CC BY-SA 4.0). Only measurements are taken from it.

A legend printed in pieces (SIN⁻¹, yˣ, 1/x, Σ+) stays one unit when the face is
stretched: the space between its pieces stays at its design size, and the
whole legend stays centred or aligned on its key.

Windows, Android and the web draw exactly the same pixels at the same size.
The automated tests check this, along with key presses at stretched sizes,
that text keeps its proportions at every size, and that state survives
switching skins.

## What's next

The HP-10, 65 and 67 follow.

Technical details, test results and the description format are in
[adaptive-skins-poc.md](adaptive-skins-poc.md).
