DM Style: images by Eric Rechlin
===============================

The 84x16 dot matrix of the "DM Style" Voyager variants is specified by four
1-bit images of 2026-11-25:


| File | User-attachment | SHA-256 |
| --- | --- | --- |
| `dotmatrix-voyager.png` (84x16) | `7f7efc0f-e399-49ea-a777-14a941aa01e6` | `e4acbd61b7986d641a7d8695009b08cc608c2d76838173d6a986e6c6c63d4b2a` |
| `running.png` (84x16) | `454c348f-f46e-4c2a-913a-fe9c9a220d96` | `d5cb687556fcf3bc63e8c8629842e3dd0e0a31249d119f842f7a1b0002e7c302` |
| `prerror.png` (84x16) | `d3f04091-aefe-44dd-9530-5f2da42603ee` | `42153960e999c8ee6abe75c6b9bacd8542472a203ee8ee0da0f2a4c354349bbc` |
| `bases.png` (84x32) | `a37e810d-56d3-4066-8e0a-a5c10f74c56d` | `0ad81bb6a016a58c2daa72ddbb2e44b888b28d0585b3794ca7d644aa1e64802a` |

(Each was posted in the project's earlier private tracker; the id is that of the posted file.)  They are
unchanged, as posted.  A photo of the SwissMicros DM15L in the same comment is
context only: nothing of SwissMicros is used.

`tools/dm_font.py` uses Pillow to extract the glyphs into `native/dm_font.c`
and writes the source pixels as `#` and `.` in the matching `.txt` files.
The `dm-font-table` CTest reconstructs all four sheets and checks every
pixel, the generated files and the source hashes.

The reconstruction keeps the comma offset after 456 and the one-column
offset of the base examples as drawn. It extracts alternate hex
shapes for 0, 8 and 6 from the first line of `bases.png`. The generated
table takes the digits, the minus, the period and the comma from
`dotmatrix-voyager.png` (the comma: the one
after 456, the one after 123 one pixel left). The letters of the other
three sheets served to reconstruct them and to draw the messages at
first; the display now draws the pixel font below.

The pixel font
--------------

A 6x8 font of 2026-11-25, shown as
8 rows of 13 characters.


| File | User-attachment | SHA-256 |
| --- | --- | --- |
| `pixelfont.png` (78x64) | `96308744-66eb-42ff-b15a-ecca75d537df` | `757ee6ab178d262384012306e0ce8f98a924bcfd736ab1bd3188ea0c471440f9` |

Unchanged, as posted.  It is 8 rows of 13 cells of 6x8 pixels: the capitals
A-Z (rows 1-2), the lower case a-z (rows 3-4), the digits with `-`, `+` and
`#` (row 5), the operators (row 6), the signs and the integral (row 7), and
further characters (row 8: x-bar, x-hat, y-hat, the
double arrow of x-exchange-y, superscript 2, x, -1 and 1, the two filled
angle arrows, subscript 0 and j, the ellipsis).  `pixelfont.txt` is its
pixels.

The numeric LCD uses the digits and radix marks of the images. Row 6 of the
pixel font supplies the slash, radical, ≤, ≥, <, >, =, ≠, →, ←, ↓ and ↑ in
that order after its first cell. Row 7 includes left and right parentheses
in reading order. Row 8 supplies the distinct filled chevrons of the 16C
window controls. The ordinary conversion arrow in a step name comes from row 6.

The entire ellipsis is shifted one pixel right in the display
font. The archived PNG and its text transcription retain the original pixels.
