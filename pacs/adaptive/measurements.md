# Voyager face measurements

The source is `HP 15C.png` in Eric Rechlin's Real Calcs
(Git blob `0e34d18182a4b74a79ddc68aafe1b8dc9103eb0a`). The full 1354 × 845
pixel image spans the case. The origin is its upper-left corner. Multiply
photo X by 1289 ÷ 1354 and Y by 797 ÷ 845 to obtain face units. One face
unit is 0.1 mm. Bounding boxes below are `left, top → right, bottom`.
The photo estimates use the long straight edges and opposing corners, with
the slight asymmetry of the photograph averaged along repeated features.

| Feature | Photo pixels | Converted face units | Drawn face units |
| --- | --- | --- | --- |
| Case silhouette | 0, 0 → 1354, 845 | 0, 0 → 1289, 797 | 0, 0 → 1289, 797 |
| Case outer corner radius | about 14 px | about 13 | 13 |
| Leading front lip | y 825 → 845 | y 778.1 → 797 | y 778 → 797 under the recess |
| Brushed aluminum bezel | 51, 1 → 1308, 232 | 48.6, 0.9 → 1245.2, 218.8 | 49, 1 → 1240, 219 |
| Brushed upper fold | y 1 → 30 | y 0.9 → 28.3 | y 1 → 28 |
| Left / right plastic rails at the bezel | x 0 → 51 / 1308 → 1354 | x 0 → 48.6 / 1245.2 → 1289 | x 0 → 49 / 1240 → 1289 |
| Plastic rail plane changes | Across the upper bezel fold and wordmark centerline | y 28 and 759 | y 28 and 759 |
| Outer LCD recess | 210, 50 → 920, 198 | 199.9, 47.2 → 875.8, 186.8 | 200, 47 → 876, 187 |
| LCD recess radius | about 13 px | about 12 | 13 |
| Visible LCD glass | 246, 60 → 886, 191 | 234.2, 56.6 → 843.5, 180.2 | 232, 55 → 846, 182 |
| Badge recess | 1179, 58 → 1281, 159 | 1122.4, 54.7 → 1219.5, 150.0 | 1122, 54 → 1220, 151 |
| Badge center | 1230, 108 | 1171, 101.9 | 1171, 102 |
| Keyboard recess | 44, 245 → 1315, 825 | 41.9, 231.1 → 1251.9, 778.1 | 42, 231 → 1247, 778 |
| Outer metallic keyboard ring | 57, 258 → 1303, 814 | 54.3, 243.3 → 1240.4, 767.8 | 54, 243 → 1235, 768 |
| Inner keyboard plate | 65, 264 → 1292, 795 | 61.9, 249.0 → 1230.0, 749.8 | 62, 249 → 1227, 750 |
| Ring interruption at the wordmark | 92, 794 → 657, 814 | 87.6, 748.9 → 625.5, 767.8 | 87, 750 → 626, 768 |
| Wordmark first glyph and vertical center | 105, 804 | 100, 758.3 | 100, 759 |
| CLEAR bracket left and right turns | x 208 and 667, y 526 → 538 | x 198 and 635, y 496.1 → 507.4 | x 198 and 644, y 495 → 505 |
| CLEAR bracket central gap | x 402 → 475 | x 382.7 → 452.2 | x 383 → 452 |
| CLEAR text center | 438, 526 | 417, 496.1 | 417, 494 |

The original LCD display, masks, digit pitch, and annunciators share a
uniform scale of 1.97 around the glass center at 539, 118. The rounded
glass fills the opening, with an inset shadow strongest at the top and
right. A factor of 797 ÷ 350 converts the original keyboard legend sizes
and within-legend offsets. The yellow shift legend row anchors are y 260.3,
385.6, 513, and 639.3.
The ENTER letters use 94% of that type size, with a 25.5-unit pitch
centered at y 618 to match the photo. The CLEAR bracket's right turn sits
54 units past the PREFIX center, matching the original Adaptive offset at
the legend scale. The side rails, bezel edges, and keyboard ring are
centered on x 644.5.

## Key centers

The centers below use the midpoints of opposing sides of the wells. A regular
grid was fitted to the rows and columns so local lighting and reflections
did not determine individual key placements. The code matrix gives all 39
key centers. ENTER is the one exception to the row center.

| Column | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Source X (px) | 136 | 257 | 378 | 499 | 620 | 741 | 862 | 983 | 1104 | 1224 |
| Face X | 129.5 | 244.7 | 359.9 | 475.0 | 590.2 | 705.4 | 820.6 | 935.8 | 1051.0 | 1165.2 |
| Row 1 (332 px, 313.1 units) | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 10 |
| Row 2 (466 px, 439.5 units) | 21 | 22 | 23 | 24 | 25 | 26 | 27 | 28 | 29 | 20 |
| Row 3 (600 px, 565.9 units) | 31 | 32 | 33 | 34 | 35 | 36* | 37 | 38 | 39 | 30 |
| Row 4 (735 px, 693.2 units) | 41 | 42 | 43 | 44 | 45 | 36* | 47 | 48 | 49 | 40 |

*ENTER is a single key centered at 741, 667 px (705.4, 629.1 units).*

| Measurement | Regular key | ENTER | Source |
| --- | --- | --- | --- |
| Base and nominal width | 7.9 mm / 79 units | 7.9 mm / 79 units | the measurements |
| Base height | 7.2 mm / 72 units | 19.6 mm / 196 units | the measurements |
| Top height | 4.5 mm / 45 units | 16.9 mm / 169 units | the measurements |
| Base top, respective rows | 277.1, 403.5, 529.9, 657.2 | 531.1 | Center minus half the base height |
| Base bottom, respective rows | 349.1, 475.5, 601.9, 729.2 | 727.1 | Center plus half the base height |
| Cutout margin around base | 4 units all around | 4 units all around | Estimated from well edges |
| Gold legend centerlines | 277, 412, 547, 681 px | 547 px | Photo |
| Drawn gold centerlines | 260.3, 385.6, 513, 639.3 | 513 | Photo placement adjusted for key spacing |

The base left and right edges are 39.5 units from every column center.
The top starts 2 units below the base top and ends at the break above the
front bevel. The cap travels 3 face units toward the display on a press.
The nominal pitch is 115.2 units horizontally. The vertical pitches are
126.4, 126.4, and 127.3 units.

## Model and orientation details

The five landscape models use the same measured case and key grid. The
HP-10C's one shift key leaves a black P/R key in the third position of the
bottom row. It uses the same code 43 that the other Voyagers assign to g.
The HP-12C uses gold brushed aluminum and a gold keyboard ring with sheen.
The bezel gradient runs from `#bca690` to `#faf2df`, and the ring starts
from `#eaddc6`. The HP-12C BOND and DEPRECIATION brackets and the HP-16C
SHOW and SET COMPL brackets follow their bundled label groupings.

Every badge uses its model's bundled HP emblem panel and outlined model
number. The middle digit has equal outline gaps to the 1 and C on the
HP-10C, HP-12C, HP-15C, and HP-16C. The emboss layers are displaced
0.75 unit on each axis, with a shadow of RGB (86, 83, 82). The left
end of the inner display well uses RGB (136, 137, 145) on the silver
models and RGB (198, 173, 141) on the gold HP-12C. The period legend
has a diameter 1.75 times that of the bundled glyph at the same scale.

Portrait faces scale the bundled 435 × 810 layouts to a 79-unit key
width. The 588 × 1106 case keeps each model's five-column arrangement,
double-width ENTER, LCD, and badge position. The key grid sits seven
units lower to clear the top keyboard ring. The front edge extends
another five units to leave room for the wordmark above the textured
lip. Both key banks share the same continuous panel and three-unit
press travel. The feet of the ring and the wordmark share the same
centerline in each orientation.

## Shared family scale

| Family | Height (mm) | Width (mm) | Face size (W × H) | Source |
| --- | ---: | ---: | ---: | --- |
| Voyager | 79.7 | 128.9 | 1289 × 797 | Measured |
| Classic | 148.1 | 81.2 | 812 × 1481 | Measured |
| Woodstock | 127 | 65 | 650 × 1270 | Published |
| Spice | 141.7 | 75.4 | 754 × 1417 | Measured |
| Topcat | 228 | 201 | 2010 × 2280 | Measured |
| HP-41 | 143 | 78 | 780 × 1430 | Published |
| HP-65/67 | 150.9 | 81.2 | 812 × 1509 | Measured |
| HP-10/19C | 165 | 86 | 860 × 1650 | Published |
| HP-01 | 48.3 | 43.8 | 438 × 483 | Measured |
