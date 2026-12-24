# The default faces

These are the notes for the vector faces that Nonpareil+ shows by
default. The faces are in `faces/`, one folder for each model (FACEPLATE-PACS.md
describes how they are built in). The HP-10C, HP-11C, HP-12C, HP-15C, and
HP-16C landscape cases measure 128.9 × 79.7 mm, with a brushed aluminum
display bezel, a metallic keyboard ring, and textured plastic around the
sides and front edge. The HP-12C has a gold bezel and keyboard ring. All five
models have portrait layouts. Resize the window vertically or choose
**View → Rotate Orientation** to use it on Windows. On the Voyagers,
**View → Variant → DM Style** switches to a two-line dot-matrix LCD while
keeping the calculator state, and **View → Variant → Default** returns to the
segmented LCD.

With **View → Keep Proportions** off, a face stretched to the window's shape
stretches its keys with it, so a key as tall as two rows still spans them. The
legends keep their proportions and stay centered on their keys.

The scale and geometry come from Eric Rechlin's Real Calcs photographs.
The model numbers use Eurostile Extended outlines.
The HP badges are Eric Rechlin's vector emblems. The legends and, on many
models, the shapes of the LED digits were taken over from earlier faceplates of
this project; the LCD digits, cases, bezels, and key shapes were drawn new.
The Emu71 71B cap supplies the key profile. The Emu48 48SX and HP 82240B
designs supply the recessed badge treatment.

The HP-75C face follows the layout of Eric Rechlin's Real Calcs photograph:
each key, legend and shifted legend, the display window and the nameplate stand
where the photograph shows them. It uses the HP-71B face's champagne surround,
glass, nameplate, grained case and key colors, with the four-sided keys of the
Classic faces. Its single-line display is a dot matrix of 32 characters. The
face is landscape only, like the calculator. Two Large Screen variants, like
the HP-71B's in Emu71+, put a monitor's glass across the whole upper panel, in
place of the LCD and the nameplate, for the HP-IL video interface's 80 x 24
characters with the calculator's own line and annunciators below them. Large
Screen keeps the whole keyboard below the glass; Large Screen, collapsed shows
the glass alone, typed on with the computer's keyboard.

The bundled Nonpareil Heros fonts are derived from TeX Gyre Heros by GUST
and include Eric Rechlin's keycap glyphs. See the GUST Font License and
LPPL text in LICENSES. The HP-01's single-story a comes from Nonpareil Jost,
a subset of Jost by Owen Earl (indestructible type*) under the SIL Open Font
License 1.1, also in LICENSES.

The HP-41C, HP-41CV, and HP-41CX portrait faces measure 78 × 143 mm.
The keyboard insert has a light plastic grain. A smooth keyboard overlay
lowers the portrait retainer. The landscape faces use the Voyager case
and LCD glass with the HP-41 keyboard arrangement and twelve-digit display.
The HP-41C uses silver trim. The HP-41CV and HP-41CX use gold keyboard rings
and gold landscape bezels. See [HP-41 family measurements](measurements-41c.md).

The HP-31E, HP-32E, HP-33C, HP-33E, HP-34C, HP-37E, HP-38C, and HP-38E
Spice faces measure 75.4 × 141.7 mm in portrait orientation. The Photo pac
photographs guide the case, keyboard, and switch placement. The caps sit in
dark openings in the smooth keyboard panel. They have straight sides,
beveled fronts, and 0.3 mm of travel on press. Both orientations have
textured case edges and a metallic wordmark strip. The landscape layout
places ENTER at the lower left and the model badge to the right of the
display. Use **View → Rotate Orientation** to switch between them on Windows.

The Classic (HP-35, HP-45, HP-55, HP-70, and HP-80), Woodstock, HP-19C,
Spice, HP-65, HP-67, Voyager, and HP-41 keys press as HP's rotate-and-click
keys do: the cap tips on its front edge. Its top and sides rise (0.5 mm on
the Classics, 0.3 mm on the Woodstock, HP-19C, Spice, HP-65, and HP-67)
while the base of the front stays in place, so the front grows taller
instead of opening a gap under the key, and the cap's outline runs straight
down its sides to the base. The front legends stretch downward by half that
amount, the key top darkens slightly, and the front brightens slightly while
the key is held. The flat ON keys of the Voyagers and the landscape HP-41,
and the HP-41's slide switches, move whole.
The HP-38C uses gold trim. The HP-31E and HP-32E have a single power switch.
Eric Rechlin supplied the HP-33C nameplate alignment and badge refinements.

The HP-21, HP-22, HP-25, HP-25C, HP-27, and HP-29C Woodstock portraits
measure 65 × 127 mm. Each Photo pac photograph guides the case and control
placement. The cases have mirrored beige sides, lightly grained keyboard
inserts, molded switch labels, and the Spice cap profile and LED colors.
The HP-25C and HP-29C carry the Continuous Memory script. The nameplates
use Eric Rechlin's black-and-blue HP emblem, with the HP-41C wordmark construction and a smooth, foreshortened
front bezel.
On all six Woodstocks, **View → Rotate Orientation** switches between the
portrait face and a landscape face with the display at upper left, the
model badge at upper right, and the HEWLETT-PACKARD strip below the keys.

The HP-19C has a chrome surround that continues from the keyboard and LED
display onto the front nameplate. **View → Rotate Orientation** switches
between the portrait face and a landscape face with the printer, LED
display, and switches on the left and the keys on the right. Both faces
show paper installed up to the exit of the smoked printer window. During
printing, the head sweeps right to left under the window, then returns as
the tape feeds. Choose Dot matrix or HP printer font (smooth) under
**Settings → Style → Printer paper**.

To inspect or animate the mechanism in the face source, hide the artwork
between `# BEGIN printer-paper` and `# END printer-paper` in
`faceplates/19c-adaptive/19c.face` or `faceplates/19c-adaptive/19c-landscape.face`. To hide it
in Nonpareil+, prefix the `rect` inside that group with `#` and reload the
face. The window shows the roller and printhead with the paper hidden.
The printhead has its own stretch anchor and redraw cover in each face.
The `paper … after-print` directive controls the live tape.

The HP-10 shares the HP-19C case, printer animation, and two orientations.
Its Photo pac image guides the flat, shallow-beveled keys, including the
double-width zero and tall plus/equals key. The caps move upward when
pressed. The molded switch labels have lit upper edges. The power track
shows a white strip next to OFF while the switch is on. The front carries
the Woodstock nameplate and HP badge.

The HP-65 portrait measures 81.2 × 150.9 mm. The Photo pac image guides its
olive-green case, chrome surround, keyboard, and card rest. The HP-67 shares
the case and layout, with its own legends and key colors.
Both have the full Hewlett-Packard nameplate with its outlined emblem.
Landscape puts the card reader and switches above the left key bank and the
display above the right key bank. Use **View → Rotate Orientation** to switch
between portrait and landscape.

The HP-45 portrait measures 81.3 × 147.3 mm. Its dark gray case has a
separate chrome strip below the smoked LED window and a thin chrome
surround along the keyboard and nameplate. The Classic keys have four
beveled edges and move upward when pressed. Landscape places the power
switch to the left of the centered LED display, with a stacked HP emblem and
model number to the right and the Hewlett-Packard nameplate along the lower
edge. The HP-35 (Version 4), HP-55, HP-70, and HP-80 use the same layout with
their original key colors and legends and molded switch labels. The HP-70 has
a cream-colored case. The HP-55's Timer / Program / Run switch sits beside the
power switch in portrait and below it in landscape.

The HP-35 defaults to Version 4. Under **View → Variant**, Versions 1, 2, and 3
have square upper keys, legends printed above the keys, and two chrome strips
below the display. Versions 1 and 2 have a wider Hewlett-Packard wordmark and
a raised dot on the 5 key. Version 1 also has a recessed indicator beside the
power switch that turns red when the calculator is on. All four versions
support portrait and landscape layouts.

The HP-91, HP-92, HP-95C, and HP-97 each use a single Topcat layout. The
printer carriage moves right to left and returns as the paper advances.
The HP-97 has six columns of small keys and a recessed holder just above
the A–E keys. On Windows, inserting a magnetic card through the Card
Library displays it in the holder.

The HP-01 wrist instrument measures 43.8 × 48.3 mm across its body and lug
bands and has a single upright face. Brushed gold bands carry the strap at the
top and bottom; the body's sides stand a little proud of them and catch the
light in a pale rim. The gold bezel is 8.2 mm deep at the top and bottom and
3.5 mm at the sides. The black anodized panel has two surfaces: above, the
red-tinted crystal with the display window, nine bubble lenses for the LEDs and
the printed HEWLETT PACKARD wordmark; below, a step down to the brushed
keyboard panel with a 7 by 4 keyboard. The R, S, D, A, M, and T keys have flush
tops for a fingertip, and R and S sit in round dishes broader than the other
keys'; the other 22 keys sit in countersunk holes for the stylus. The copper key
tops carry cream legends. Every key sinks and darkens when pressed. The gold
shift legends sit centered between the second and third rows, with a
single-story a and exchange arrows with filled heads. The lit digits glow inside
the outlined bubble lenses. The scale and layout come from Eric Rechlin's
photograph of the watch.

The HP-01 has four variants under **View → Variant**: **Gold, black keys**
(the default), **Gold, bronze keys**, **Silver, black keys**, and **Silver,
bronze keys**. The silver case is the gold one fully desaturated. The early
watches had bronze key tops; later ones had black key tops, as in the Real
Calcs photograph.
