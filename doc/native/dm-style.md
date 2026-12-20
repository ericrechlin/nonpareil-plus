# DM Style for the Voyager calculators

DM Style is an optional adaptive appearance for the 10C, 11C, 12C, 15C
and 16C. Choose it in View → Variant on Windows, the Variant menu on
Android, or the variant selector on the web. The landscape and portrait
faces use the same keyboard geometry as the regular adaptive skin and
share its firmware menu. A live appearance change keeps the running
firmware and calculator state.

The original LCD contains an 85×17 dot matrix on the left and the
annunciators on the right, in three rows (below). The top line shows Y.
The bottom line follows the live display, including program steps and
the 16C's current X window. In engineering and scientific notation the
exponent uses the last three cells, with no printed E. "Running" uses the
center of the display; an error takes the lower line (below). In PRGM mode
the upper line names the step on the lower line (below). While the CPU runs,
the latest idle sample of Y stays visible whenever the display shows a number.
On the HP-16C, the integer Y sample is formatted in the base on the live X
display, including while SHOW is held or a base key is being processed.

In PRGM mode the upper line shows the name of the step
whose keycodes the lower line shows, right-aligned in the pixel font:
"Program Top" on line 000, the mnemonic of the keycodes on every other line,
such as "STO 5", "STO ÷ 5", "f LBL A", "GTO .5", "f HYP SIN", "g TEST 6" or
"STO MATRIX A". A step of a shifted key starts with the shift, f or g, as in
Program Memory ("f DIM B"). The name is read from the display alone, so a held R/S in RUN
mode shows the same lines while it runs, where the upper line used to show
the stack. `tools/dm_steps.py` builds the tables of `native/dm_steps.c` from
the key legend tables (`tests/hp{model}-keyboard-legends.tsv`) and the lists
of every key sequence each calculator's ROM keeps as one step
(`tests/dm-style/steps-{model}.txt`: 232, 255, 256, 688 and 243 keycodes on
the 10C, 11C, 12C, 15C and 16C). `tests/dm_steps.c` keys every line of the
lists into the emulated calculator and reads it back.

The digits, the minus, the period and the comma use the digit shapes and
regular slot positions from the numeric example. Column 84, one past
the fourteen text cells, gives the period or comma after a ten-digit number the
same spacing as one inside the number. Every letter and every
other symbol is Eric Rechlin's pixel font (a 6×8 font with 5×7 glyphs), including the 16C's hexadecimal letters, which are
plain A, B, C, D, E and F, and its base markers h, b, o and d.
Words are drawn a character every 6 px, and a glyph may have a pixel in the
blank column between characters, as drawn the comma's lower pixel. The ellipsis moves one
column right of the original sheet. In a step name, periods and commas each occupy a centered cell.
In an error message, a period takes no cell:
it is drawn after the character before it, its two pixels in the blank column
between the cells, as a digit's decimal point is drawn in the slot after its
digit. "Running" appears in the middle rows, starting at the first digit cell.
Integer Y shows its least-significant eight digits followed by the base letter. The stock 16C supports words up to 64 bits and
the 16C+ firmware supports up to 128 bits.

Numeric stack lines retain the original drawing's row origins, 0 and 8.
A step name takes rows 0–7. Row 8 separates its descenders from the keycodes,
which take rows 9–16 including comma tails. Errors use the same separator.
The numeric comma tail can still approach the digit below it as in the original
example. The display tests compare the complete rendered program names on all
five ROMs with the reference sheet and exercise every font glyph over every
numeric cell.

the reference images and their provenance are in
[tests/dm-style/SOURCES.md](../../tests/dm-style/SOURCES.md).
`tools/dm_font.py --check` reconstructs the source sheets pixel for pixel,
including the alternate hex shapes that appear in the illustrations.

The comma is the second one of the numeric example:
each of its two pixels one pixel left of the first, the lower one in the
blank sixth column of the digit before it.

Errors keep "Error n" or "Pr Error" on the lower line,
where the calculator shows it, and the upper line shows the name of that error
on that model, left-aligned from the first digit cell in the pixel font, which
leaves thirteen cells for the error name. A period takes no cell,
so every one of them fits whole ("Insuffic Mem", "Incompat Matr", "Not
Float Reg"), and the ellipsis appears only where his text has it ("y÷0, LN 0,
…", "Flag/Win/GTO…"). `tests/dm-style/errors-{model}.txt` has, for each error,
the error list of the back label as it prints it (the HP-12C's label has none:
its owner's handbook names them), kept for reference, and his text;
`tools/dm_errors.py` builds `native/dm_errors.c` from it and fails on a text
that does not fit the line or has a character the font has not got, and
`tests/dm_errors.c` raises errors on the emulated calculators, reads both
lines back, and checks that each text is drawn exactly, periods included.

Annunciators take the right of the glass in three rows,
as drawn: f g C PRGM / GRAD USER / D.MY BEGIN. A label's place is
its text's; G and RAD touch and read GRAD (RAD alone is radians); the font is
as large as the widest row allows. The stock "*", which no Voyager ROM lights,
takes the middle of the second row. What each model lights: f and PRGM on all
five; g on all but the 10C, which has one shift key; USER on the 11C and 15C;
RAD and GRAD on the 11C and 15C (the 10C's ROM lights them too, after f DEG
and f →RAD, which are not mode keys there); C in complex mode on the 15C; BEGIN
and D.MY on the 12C. `tests/dm_annunciators.c` checks the rows and that every
label is whole at every size and orientation, and lights each of them on the
emulated calculators (dm-annunciators).
