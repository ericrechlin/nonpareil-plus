# HP-41 family face measurements

Each design unit represents 0.1 mm. The portrait face measures 780 × 1430
units, or 78 × 143 mm. The HP-41C photo supplied the case, key and nameplate
geometry. The HP-41CV photo supplied the raised retainer position. Both are
from Eric Rechlin's Real Calcs photographs.

The source HP-41C photograph is 838 × 1543 pixels. To estimate dimensions,
multiply source x by 780/838 and y by 1430/1543. The right-hand case and ring
edges are reflected about x = 390. Coordinates below are rounded from the
photograph and regularized across banks.

| Feature | Geometry in design units |
| --- | --- |
| Outer ridge | Maximum width 780. Top shoulder y = 16. Bottom corners x = 21 and 759 at y = 1409. |
| Upper panel | Right edge x = 734 at y = 62 and x = 739 at y = 309. |
| LCD | Origin (62.02, 78). Bundled LCD and rim scaled uniformly by 2.30. |
| Upper switches | Center y = 257. Centers x = 120.5, 258.5, 521.5, 659.5. Caps 124 × 35. Paired caps are 14 units apart. |
| Keyboard ring | Right edge x = 720 at y = 359, tapering to x = 704 at y = 1354. Outer top y = 346, bottom y = 1364. |
| Keyboard insert | Inset 8 units from the ring. |
| Retainer | Center x = 390. Upper grip y = 265, lowered grip y = 284. Lowered tongue ends at y = 356. |
| Main key rows | Centers y = 435, 558, 681, 804, 927, 1050, 1173, 1296. |
| Five-column bank | Centers x = 145, 267.5, 390, 512.5, 635. |
| Four-column bank | Centers x = 145, 304, 466, 628. |
| Main and operator caps | 81 × 70, with a 25-unit front face. |
| Key wells | Extend 4.5 units beyond the main caps on each side. |
| Numeric caps | 90 × 70, with a 25-unit front face. |
| ENTER cap | 203.5 × 70, centered at x = 206.25. |
| Nameplate | Face-on width 662, depth 62, centered about (390, 1413) on the smooth rim. |
| HP-41C badge | Original HP-34C badge at 65 units face-on width, preserving its aspect ratio. |

The nameplate's lower edge is 98.2% as wide as its upper edge. For a face-on
point (x, y), with y measured from the middle of the strip, set
`v = 0.5 + y/62` and `w = 1 + (1/0.982 - 1) × v`. The projected
point is `X = 390 + (x - 390)/w`, `Y = 1413 + 62 × 0.37 × (v/(0.982 × w) - 0.5)`.
The resulting 23-unit projected depth matches the front lip in the photograph.
The same projective transform applies to the plate corners, badge, and
lettering. On the HP-41C, the outlined Hewlett-Packard wordmark and model
glyphs use the original Adaptive HP-27's Nonpareil Heros Bold typeface.
The HP-41CV and HP-41CX use the emblem and larger model lettering from their
original Adaptive faces. Their wordmark aligns the two rows of the HP-10B
Adaptive Eurostile outlines on one baseline with a centered dot.

The 1289 × 797 landscape case uses the HP-15C surround and LCD glass, with the
bundled HP-41 landscape key arrangement and a two-row ENTER key. The
alphanumeric digit origin is y = 86.42. The blue ALPHA key uses the Adaptive
HP-48GX alpha outline. The model numbers use Eurostile Extended outlines.
The HP-41CV and HP-41CX use the HP-12C bezel and keyboard ring colors.
On-screen overlays take their positions from the keys.
