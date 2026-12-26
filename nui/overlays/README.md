# Keyboard overlays

This folder holds the keyboard overlays that **View > Overlay** (on Android,
**View > Settings > Overlay**) offers. An overlay relabels
a keyboard's faceplate, the printed area around the keys, and can relabel the tops of keys
it names. Each overlay is one `.nov` text file, for one family of keyboards, in that
family's folder:

* `41/`: the HP-41C, HP-41CV and HP-41CX.
* `voyager/`: the Voyagers, HP-10C to HP-16C. The HP-15C Aviation Pac's overlay and the
  Finance Pac's are here.
* `75/` holds the HP-75C's overlays: Data Comm, Diagnostic ROM, Text Formatter and VisiCalc.

`overlays.xml` lists the overlays in the order the menu shows them, a `<family>` for each
folder. The menu shows only the family of the calculator in use.

You can change an overlay by editing its file (in a text editor, or in Face Editor, which
draws it on a face as you edit), and add one by putting a new file in its family's folder
and listing it in `overlays.xml`. Nonpareil+ reads the index and the files when it starts
(on the web, when a calculator with overlays is first opened), so restart it, or reload
the page, to see a change. **View > Overlay > Browse...** shows a file from anywhere
without listing it.

On Android the overlays are installed with the app and are not editable in place. Put
your own `.nov` files in the app's `overlays` folder on the device's storage
(`Android/data/org.nonpareil.plus/files/overlays`): the menu lists them under
**My Overlays** in their family the next time you open a calculator. **Browse...** shows
a file from anywhere.

## The index: `overlays.xml`

```xml
<?xml version="1.0" encoding="UTF-8"?>
<overlays version="2">
  <family name="41">
    <overlay file="41/alpha.nov"/>
    <group name="Application Pacs">
      <overlay file="41/application-pacs/math-intg.nov"/>
    </group>
    <group name="My Overlays">
      <overlay file="41/mine/survey-field.nov"/>
    </group>
  </family>
  <family name="voyager">
    <overlay file="voyager/aviation-pac.nov" models="15c 15c-192"/>
  </family>
</overlays>
```

* `<overlays version="2">` holds a `<family>` per keyboard, `name="41"`,
  `name="voyager"` or `name="hp75"`, each holding `<overlay>` and `<group>` elements in menu order.
* `<overlay file="..."/>` is one menu item. `file` is the `.nov` file's path below this
  folder (subfolders are allowed; `..`, drive letters and absolute paths are not). The menu
  shows the file's `name` statement. A file is read when it is chosen: if it cannot be read
  or has an error, the menu item stays and choosing it shows why. The file's `family`
  statement must name the family it is listed in.
* `models="..."` (optional) lists the models of the family the overlay is for, by the
  calculator's model ID; the menu of another model leaves it out. The Aviation Pac is a
  set of HP-15C programs, so its overlays are for the `15c` and the `15c-192`.
* `<group name="...">` is a submenu holding `<overlay>` elements. Two groups with the same
  name are one submenu.
* At most 512 overlays and 64 groups in all. The path without `.nov` (for example
  `application-pacs/math-intg`) identifies the overlay in a saved state, so keep it when you
  edit a file.

An overlay file can also come with a module: a `.nov` file beside a `.mod` file, with the
same name, is shown when that module is plugged in (unless you chose an overlay yourself).

The overlays made for a bundled HP-41 module (those the HP-41 Modules Browser lists with it,
`roms/41-modules/browser-notes.tsv`) are listed at the top level of the menu as well while the
module is plugged in, in a section of their own after the submenus, before **Browse...**.

## The overlay format (`.nov`)

It is a vector format: text, rectangles, lines and filled paths, drawn at any size on any of
its family's faces (for the 41: portrait and landscape, 41C, 41CV and 41CX, and the
blank-keys variants; for the Voyagers: the landscape and portrait faces) on all three
platforms (Windows, the browser and Android). Nothing in a file is a bitmap.

### What an overlay replaces

The adaptive faces mark their faceplate for it (`tag frame`, `tag panel`, `tag legend`,
`tag key-legend`, `tag key-front` and `tag wordmark` in the `.face` files):

1. the **frame** (the line round the keyboard) takes the overlay's `edge` color,
2. the **panel** inside it takes the overlay's `plate` color,
3. the faceplate's own printed **legends** (the gold shifted legends over the keys) and its
   **wordmark** (HEWLETT·PACKARD under the keys) are dropped, unless the overlay says
   `keep legends`; then only the legends over its `unlabel` keys are, and the wordmark only
   with `unlabel wordmark`,
4. the overlay's elements are drawn over the plate,
5. the keys are drawn over all of that, so the plate's elements never cover a key, and
6. the elements after `layer keys` are drawn last, on the key tops. A key named by `relabel`
   loses its own top legend (the white one); the legend on its front (the blue one) stays.
   A key named by `relabel KEY front` loses the legend on its front instead, and the overlay's
   texts at that key's DY `front` are drawn there, with the key.

A face replaces a key's top only where it marks the top as a legend an overlay can drop (the
HP-41 Default faces do). On a face that doesn't, a `relabel`
key keeps its printed top and the overlay's elements on it after `layer keys` are not drawn, so
the old and new names never stand on each other. The elements after `layer fallback` are drawn
there instead: they belong on the plate, like any other element, and give a relabeled key's
name a place as an ordinary legend (above the key, say). They are drawn only for a `relabel`
key whose top the face keeps, so on a face that takes the new tops they are not drawn at all.
The elements after `layer replaced` are the mirror: on the plate, drawn only for a `relabel` key
whose top the face takes, so not where the fallback stands. A legend over the key that the
fallback has to move (to make room for the relabeled name) goes there in both layers, one
position in each.

The display and the 41's top row (ON, USER, PRGM, ALPHA) are not part of the overlay. Without a `plate` or `edge` statement the face's own color stays.

### Coordinates: relative to the keys

Every position is `KEY DX DY`: the top left corner of key `KEY` plus `DX` key widths and `DY` key heights.
On the 41 a key's code is 11 to 15 for the first row, 21 to 25, 31 to 35, 41 to 44 with ENTER as 41, 51 to
54, 61 to 64, 71 to 74, 81 to 84, and 1 to 4 for the top row. On a Voyager it is the row and column, 11 to
19 and 10 for the first row, 21 to 29 and 20, 31 to 39 and 30 (ENTER is 36), 41 to 49 and 40. `DX` and `DY` may be negative or more than 1. A legend over a key is
`DY` about -0.25; one in the row gap below it, about 1.25. A key more than half again as tall as it is wide
(the landscape face's ENTER) counts as one row high (0.85 of its width), so its legends sit as on the portrait face.

`DY` can also be `legend`: the height of the face's own legend over that key (with `keep legends`, the one
an `unlabel` dropped), so a new legend stands exactly where the old one did on every face. A text's
`DY` can be `front`: the height of the legend printed on the key's front (a Voyager's blue legend, which
`relabel KEY front` drops); the text is drawn in its place in either key state, `DX` across the key.
`front-N` and `front+N` stand `N` ems of the text (0 to 2) above or below that line, for a front
of two lines: `front-0.55` and `front+0.55`.

A text's point can also be `wordmark DX DY`: `DX` and `DY` across the box of the face's wordmark's ink
(0 0 its top left, 1 1 its bottom right), for an overlay's name in the wordmark's place
(`unlabel wordmark`), on every face.

A `ring` name stands in the ring's bottom line at its left: where the face prints its wordmark in the
line (the Voyagers, the landscape 41s), in its place, the line after it moved to stand as far from the
name as it stood from the wordmark (or past the overlay's own printing that crosses the line, a legend
under the bottom row, but never further than it stood for the wordmark); on a ring drawn as one outline (the portrait 41s), past its corner,
a stretch of the line painted out for it in the plate's color. It drops the face's wordmark. A name too
long for its line is set closer, then condensed. A board has none.

So the same file fits the portrait face and the landscape face (for the 41, the DM41L's ten-column key
layout), and any stretch of either. An element that names a key the face lacks is skipped.

Sizes (text size, radius, stroke width) are **design pixels of the family's first face** (the 41's
portrait face, 327 x 619; the Voyagers' landscape face, 566 x 350; the HP-75's Default face, 1662 x 832) and scale uniformly, as the face's own
text does. A face that uses different units declares `overlay-scale N` to convert these sizes to its design
units. Positions always follow the key boxes. Text size is the em size; the capitals of the keyboard font
(TeX Gyre Heros) are 0.729 em high.

Legends should be centered over their key, lie inside the keyboard ring and stay off the
key wells. Draw a 41 overlay for the portrait face: on the landscape faces, where the keys
stand closer, a legend that would run into a key or the ring, or into another legend, is
drawn smaller (down to 4.5 design pixels), keeping its place.

### Statements

A file is UTF-8 text, one statement per line. Blank lines are ignored, and so is `#` followed by a space (a
comment); `#RRGGBB` is a color. Strings are in double quotes and cannot contain one. At most 64 tokens to a
line (a longer path continues with `path+`), 2048 elements and 8 MB.

| Statement | Meaning |
|---|---|
| `overlay 1` | first statement; the format version |
| `name "Alpha"` | the name shown in the menu (required) |
| `description "..."` | optional |
| `family 41` | the keyboard family, `41`, `voyager` or `hp75` (required). Files saved by Face Editor 1.0 can also say `model 41` for the HP-41C, HP-41CV and HP-41CX. |
| `source "..."` | optional provenance, for people |
| `color NAME #RRGGBB [face FACECOLOR]` | a named color (`#RRGGBBAA` has alpha); a color is a name or `#RRGGBB` anywhere. With `face`, a face that has a color named `FACECOLOR` (such as `gold` and `blue`: see its `.face` file) gives its own instead, so one file takes each face's colors; `frame` and `panel` are, on a face without a color of that name, its ring's and its plate's |
| `plate COLOR [edge COLOR]` | the faceplate's fill, and its frame's color |
| `ring SIZE COLOR [bold\|medium] "TEXT"` | the overlay's name in the keyboard ring's bottom line, which breaks for it, as for a Voyager's wordmark (see below) |
| `ring wordmark "TEXT"` | the same in the face's wordmark's lettering: its font, size, color and letter spacing |
| `keep legends` | the face's own legends stay (but for those `unlabel` names) |
| `unlabel KEY` | drop the face's legend over the key (with `keep legends`) |
| `unlabel wordmark` | drop the face's wordmark too (with `keep legends`); a text at `wordmark DX DY` needs it |
| `relabel KEY` | drop the legend on the key's top; draw the new one after `layer keys` |
| `relabel KEY front` | drop the legend on the key's front; a text at the key's DY `front` stands there (and needs it) |
| `layer plate`, `layer keys`, `layer fallback` or `layer replaced` | where the elements that follow are drawn: over the plate (the default), on the keys, over the plate in place of a relabeled key's new top where the face keeps its own, or over the plate only where the face takes the relabeled key's new top |
| `text KEY DX DY SIZE COLOR ALIGN [bold\|medium] [xscale F] "TEXT"` | a legend. `ALIGN` is `left`, `center` or `right` about the point; the point's `DY` is the middle of the capitals. `xscale F` (0.25 to 4) makes it `F` times as wide at the same height: below 1, condensed, for a word too wide for its room |
| `rect KEY DX DY W H [radius R] [fill COLOR] [stroke COLOR WIDTH]` | a rectangle; `W` and `H` are in key widths and heights of `KEY` |
| `rect KEY DX DY to KEY DX DY [radius R] [fill COLOR] [stroke COLOR WIDTH]` | a rectangle with each corner positioned relative to its own key |
| `line KEY DX DY KEY DX DY WIDTH COLOR` | a line with round ends |
| `path COLOR CMD...` and `path+ CMD...` | a filled outline (non-zero winding), contours close themselves. `CMD`: `M p`, `L p`, `Q c p` (quadratic), `C c c p` (cubic), `Z`, each `p` and `c` a point `KEY DX DY` |
| `board W H` | the overlay replaces the keyboard with a board of its own, `W` x `H` units (see below) |
| `button CODE board X Y W H [radius R] [key "C"]` | a button of the board: the box at `X Y`, `W` x `H` board units, presses key `CODE`; `key` names a character of the computer's keyboard that presses it too |

Text is set in the face's own fonts: letters, digits, most punctuation and the symbols the shipped
overlays use. A legend using a character the fonts lack is refused with a message naming it; the
shipped overlays draw `⊢` and the angle sign `∡` as lines, which no font here has. Draw such a symbol
with `line` or `path`.

### A keyboard of its own: `board` and `button`

Some overlays cover the whole keyboard and have keys of their own: the Laitram XQ2 is a pad of
sixteen buttons, each pressing one HP-41 key through a bump on its back. `board W H` makes such
an overlay:

* The board fills the area inside the keyboard ring (the frame round the keys), on every face. To
  fill it, its units may be up to 15% longer one way than the other: a portrait face's ring is a
  few percent taller, for its width, than the XQ2's pad. Where the ring is far wider or taller than
  the board (the landscape faces), the board is as large as fits, in the middle. Where the ring
  narrows (the 41's, toward the bottom), the board is made only as much smaller as keeps its
  elements inside it.
* A point `board X Y` is `X` and `Y` units from the board's top left corner, and an element placed
  at one takes its sizes in board units too: a rectangle's `W` and `H`, and a text's height, across
  and down. Radii and line widths follow the smaller of the two.
* With a `plate` color, the board's plate is the whole inside of the ring when the board fills
  it. On a face where it doesn't, the plate is a card of the board's own size. A board draws no
  plate of its own.
* The face's keys inside the ring are hidden: the ring is drawn again over them, and the board's
  elements over that. The face's legends and wordmark are dropped (a board cannot `keep legends`,
  `unlabel` or `relabel`), and it has no `layer keys`, `layer fallback` or `layer replaced`. The keys outside the ring (the 41's ON,
  USER, PRGM and ALPHA) and the display stay.
* A key inside the ring answers only through a `button`: a click, a touch or a held press on the
  button presses its key, as a click on the key itself would, and the key's own box is gone, so a
  click elsewhere on the board presses nothing. A key of the computer's keyboard that would press a
  hidden key does nothing; a button's `key "C"` (one character, such as `"7"` or `"+"`) presses
  that button instead.
* The elements after a `button`, up to the next `button` or `layer plate`, are that button's art.
  While the button is held its art is drawn a little lower (a twentieth of its height) and darker,
  under a shade the shape of its box (with its `radius`); the rest of the board does not move. Keep a
  button's art inside its box: a part outside it would stay where it was while the button is held.

The parser refuses a `button` before `board`, a box that leaves the board or has no size, two
buttons whose boxes overlap (they may touch), a second button for one key, a key that is not
inside the family's keyboard ring (the 41's 11 to 84; a Voyager's 11 to 49, 10 to 40, but 46),
two buttons with one `key`, and a board with no button. At most 64 buttons.

```
overlay 1
name "Two keys"
family 41
plate #f7f7f2
board 100 150
button 52 board 10 10 35 30 radius 3 key "1"
rect board 10 10 35 30 radius 3 fill #2fd47c
text board 27.5 25 14 #1a2420 center bold "1"
button 84 board 55 10 35 30 radius 3
rect board 55 10 35 30 radius 3 fill #93d6c8
text board 72.5 25 14 #1a2420 center bold "RUN"
```

### Example

```
overlay 1
name "Example"
family 41
color gold #fcca77
plate #1a1f23 edge gold
text 11 0.5 -0.25 7 gold center bold "A"
text 33 0.5 -0.25 7 gold center bold "ASTO"
line 32 0.5 -0.4 32 0.5 -0.1 0.9 gold
rect 81 -0.12 1.1 2.1 0.2 fill #1a1f23
text 81 0 1.18 5 gold left bold "EXAMPLE"
```

A Voyager overlay that keeps the face's legends, renames the A key's program and relabels
the 7 key:

```
overlay 1
name "Voyager example"
family voyager
keep legends
unlabel 11
text 11 0.5 legend 10.1 #c8d255 center "Lat.Lon"
layer keys
relabel 17
text 17 0.5 0.34 10.5 #c8d255 center "C'→F'"
```
