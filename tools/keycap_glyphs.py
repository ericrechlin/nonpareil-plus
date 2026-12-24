#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Eric Rechlin's keycap glyph shapes for the adaptive faces.

the keycap fonts (third_party/fonts; README there) draw every key of
the HP-15C and HP-16C as one glyph inside a key frame. The faces need only
the symbol shapes HP printed: the tailless arrows, the stacked exchange
arrows, the x and y variables, sqrt with its bar, Sigma, the wide slash,
the filled-triangle arrows, the serifed variable I, x-bar, the circumflex
for y-hat/x-hat and the integral with its limits. This module takes those
contours out of the keycap glyphs, drops the frame, scales them to the text
font's cap height and adds them at private-use code points to a face's font
subset. The HP logo (U+E000, for the HP-65/67/97 cards' badge) is
hp-emblem-card.svg (third_party/emblems, tools/hp_logo.py). Plain text is TeX
Gyre Heros (tools/face_fonts.py).

    KEYCAP: code point -> (source font, source character, contour indices,
                           meaning used by the legend tests)

tools/subset_face_fonts.py calls add_glyphs() for every private-use
character a face prints.
"""
import hashlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FONTS = ROOT / 'third_party/fonts'
SOURCES = {  # file -> SHA-256 (third_party/fonts/SHA256SUMS)
    'HP_15c_v2.0.ttf': None, 'HP16C.ttf': None,
}
for _line in (FONTS / 'SHA256SUMS').read_text().splitlines():
    if _line.strip():
        _digest, _name = _line.split()
        SOURCES[_name.lstrip('*')] = _digest

# Contour indices were chosen by drawing every contour of each keycap glyph
# (frame = the two contours spanning the full key height).
KEYCAP = {
    0xE100: ('HP16C.ttf', '<', [2], '<'),               # STO's g legend: tailless arrow
    0xE101: ('HP16C.ttf', '>', [0], '>'),               # RCL's g legend
    0xE102: ('HP_15c_v2.0.ttf', 'X', [0, 1], '≷'),      # exchange: > over <, tailless
    0xE103: ('HP_15c_v2.0.ttf', '!', [0], 'x'),         # the variable x
    0xE104: ('HP_15c_v2.0.ttf', 'Y', [0], 'y'),         # the variable y
    0xE105: ('HP16C.ttf', 'q', [0, 1], '√x'),           # sqrt with its bar over x
    0xE106: ('HP_15c_v2.0.ttf', '∑', [0], 'Σ'),
    0xE107: ('HP_15c_v2.0.ttf', '∕', [1], '/'),    # the wide slash of 1/x, R/S
    0xE108: ('HP_15c_v2.0.ttf', ':', [2], '→'),         # filled-triangle arrows
    0xE109: ('HP_15c_v2.0.ttf', '(', [0], '↑'),
    0xE10A: ('HP_15c_v2.0.ttf', ')', [0], '↓'),
    0xE10B: ('HP_15c_v2.0.ttf', '−', [0], '←'),         # the 15C's back-arrow key
    0xE10C: ('HP16C.ttf', 'I', [0], 'I'),               # the serifed variable I
    0xE10D: ('HP_15c_v2.0.ttf', '’', [0, 1], 'x̄'),  # x-bar, the bar spanning the x
    0xE10E: ('HP_15c_v2.0.ttf', 'j', [5, 0], 'ŷ'),      # y-hat
    0xE10F: ('HP_15c_v2.0.ttf', 'f', [0, 1, 2], '∫ʸₓ'),  # integral, x above y
    0xE111: ('HP_15c_v2.0.ttf', ':', [2], '←', 'mirror'),  # the small arrow, pointing left
    # The arithmetic keys (the symbols stay these; Heros's
    # are text-sized), and less-or-equal (x≤y).
    0xE112: ('HP_15c_v2.0.ttf', '÷', [0, 1, 2], '÷'),
    0xE113: ('HP_15c_v2.0.ttf', '+', [0], '+'),
    0xE114: ('HP_15c_v2.0.ttf', '-', [0], '−'),
    0xE115: ('HP_15c_v2.0.ttf', '*', [0], '×'),          # the × key is at '*'
    # 0xE116 (≤) is drawn below, not the font's own.
    # The e of eˣ (2026-11-19): the e of the eˣ keycap, U+0027
    # (APOSTROPHE) of HP_15c_v2.0.ttf: contours 0 and 1 (the e and its eye);
    # 2 is the x, 3 and 4 the key outline. (An earlier change took the 'e' cell, the
    # DSE key: a D.)
    0xE117: ('HP_15c_v2.0.ttf', "'", [0, 1], 'e'),
    # The 67's R↑ and R↓: not the regular arrows
    # but the x≷y chevrons rotated to point along the R - HP 67.jpg prints
    # the filled less-than shape on both keys ('rotate90': contour 0 of the
    # same 'X' cell as U+E102, and its contour 1).
    0xE122: ('HP_15c_v2.0.ttf', 'X', [1], '↑', 'rotate90'),
    0xE123: ('HP_15c_v2.0.ttf', 'X', [0], '↓', 'rotate90'),
    # The x of an overlay's LASTx, LAST x and CLx/A: the variable x grown
    # (GROWN) to the capitals' height, as the face's own LASTx and CLx draw it.
    0xE12E: ('HP_15c_v2.0.ttf', '!', [0], 'x'),
}
GROWN_X = '\uE12E'
GROWN = {0xE12E}

KEYCAP_E = chr(0xE117)             # the e of eˣ
E_X = KEYCAP_E                     # the same glyph
# x-hat: the x variable with the y-hat's circumflex over it.
# x̂: the hat raised 127 units, so 165 (0.12 of the keycap capitals) of space
# separate it from the x, as for ŷ below (0.16: "the hat too low,
# almost blending into the letter below"; the glyphs left 38 and 61).
COMPOSED = {0xE110: ([('HP_15c_v2.0.ttf', '!', [0]), ('HP_15c_v2.0.ttf', 'j', [0], 127)], 'x̂'),
            # The Topcats' ŷ ("the y as big as the
            # y in y^x"): the y variable itself — the y of the own y-hat
            # glyph is 139 units shorter — with the same circumflex, raised
            # 243 units to leave the same 165 of space over it.
            0xE118: ([('HP_15c_v2.0.ttf', 'Y', [0]), ('HP_15c_v2.0.ttf', 'j', [0], 243)], 'ŷ'),
            # y-bar (the Structural-Stress SECTION overlay's →x̄,ȳ,A): the y with
            # x̄'s bar (contour 0 of the '’' cell), raised 88 units to stand 155 above the y's
            # arms (1214), as x̄'s stands above its x.
            0xE126: ([('HP_15c_v2.0.ttf', 'Y', [0]), ('HP_15c_v2.0.ttf', '’', [0], 88)], 'ȳ')}
# Contours raised within a keycap glyph: {code point: {source contour index: units up}}.
# ŷ's hat (contour 0 of the 'j') 104 units, to 165 above the y.
RAISE = {0xE10E: {0: 104}}
# Keycap symbols drawn in a bold legend at their regular weight, not emboldened
# with it (0.16: a primary √x "almost too bold", back to its
# previous weight, so more space between the x and the radical). The open
# triangles ◁▷ (U+E125), the angle sign ∡ (U+E127) and the filled
# triangles ◂▸, the starburst characters and ⊢ (U+E128 to U+E12D; U+E12F) are
# drawn at the card's strokes already: emboldened, the open triangles' holes would close.
LIGHT_IN_BOLD = {0xE105, 0xE125, 0xE127, 0xE128, 0xE129, 0xE12A, 0xE12B, 0xE12C, 0xE12D, 0xE12F}
HP_LOGO = 0xE000            # the HP logo: the hp-emblem-card.svg
LOGOS = frozenset({HP_LOGO})

MEANING = {cp: v[3] for cp, v in KEYCAP.items()}
MEANING[0xE10B] = '←'      # both left arrows read the same
MEANING.update({cp: v[1] for cp, v in COMPOSED.items()})
MEANING.update({cp: 'hp' for cp in LOGOS})

KEYCAP_CAP = 1400           # cap height of the key lettering (units)
SIDE = 70                   # side bearing of an added glyph (units)


def _drawn(strokes, rects, px_cap=42):
    """Contours (as _contours returns them, in keycap units) for a glyph
    drawn from straight strokes and rectangles measured in photograph
    pixels, y up from the baseline, with the lettering's cap height px_cap.
    Strokes are (x0, y0, x1, y1, width); every contour is wound clockwise,
    like the TrueType keycap sources, so overlaps fill as one."""
    u = KEYCAP_CAP / px_cap
    polys = [[(x0, y0), (x0, y1), (x1, y1), (x1, y0)] for x0, y0, x1, y1 in rects]
    for x0, y0, x1, y1, w in strokes:
        dx, dy = x1 - x0, y1 - y0
        n = (dx * dx + dy * dy) ** 0.5
        ox, oy = -dy / n * w / 2, dx / n * w / 2
        polys.append([(x0 + ox, y0 + oy), (x1 + ox, y1 + oy), (x1 - ox, y1 - oy), (x0 - ox, y0 - oy)])
    out = []
    for poly in polys:
        area = sum(xa * yb - xb * ya for (xa, ya), (xb, yb) in zip(poly, poly[1:] + poly[:1]))
        if area > 0:
            poly = poly[::-1]                # clockwise (y up)
        pts = [(round(x * u), round(y * u)) for x, y in poly]
        out.append([('moveTo', [pts[0]])] + [('lineTo', [p]) for p in pts[1:]] + [('closePath', [])])
    return out


# The first HP-35's own arrows ("the arrow on ENTER and the
# arrows in x-exchange-y were different on the early 35 than any other
# models"), measured on the Wikimedia photograph of a version 1 HP-35
# (HP-35_Red_Dot.jpg, SHA-256 e38fa870..., CC BY-SA 4.0), whose key lettering
# is 42 px high: an open arrow (a stem and two strokes, 6 px wide, 38 px wide
# head), and two harpoons, 26 px bars 25 px apart, the upper pointing right
# with its barb above, the lower pointing left with its barb below.
def _contour(pts):
    """One closed straight-line contour, in keycap units, as _drawn returns them."""
    return [('moveTo', [pts[0]])] + [('lineTo', [p]) for p in pts[1:]] + [('closePath', [])]


# Less-or-equal and greater-or-equal:
# the equals bar parallel to the stroke above it - the chevron's
# lower line, slanted up to the left, not level as the font draws it - and
# more room between the two (the font's 52-unit gap, the too), so at
# small zoom the glyph reads ≤ and not <. The glyph keeps the font's own
# height (keycap units y 1..1241: it changes shape, not size) and the bar is
# as thick, perpendicular, as the chevron's strokes: the chevron is the
# font's own (HP_15c_v2.0's ≤, contour 0) scaled to about 0.922 about its middle
# and set with its top at 1241, leaving a 120-unit vertical gap. The bar is
# 155 units thick vertically (about 135 perpendicular to the stroke). Both contours
# are wound as the font winds them (clockwise; the first bar was wound
# the other way, which face_fonts.embolden grew inward instead of outward,
# thinning the bar in the medium and bold fonts). ≥ is the same, mirrored
# (its contours reversed, to keep their winding).
_LE_CHEVRON = [(1007, 1088), (431, 757), (1007, 429), (1007, 276), (233, 719), (233, 796), (1007, 1241)]
_LE_BAR = [(233, 444), (233, 599), (1006, 157), (1007, 156), (1007, 1)]


def _mirror(contour):
    """A contour mirrored in x (about the glyph's middle) and reversed, so it
    keeps the winding of the original."""
    return [(1240 - x, y) for x, y in reversed(contour)]


# HP-10 paper advance, from the press photo: an outlined head over a
# narrower stem. The head is 500 units tall; the stem below its wings is
# half that, as the photograph's ("the tail of that
# arrow is too long"; it was as tall as the head). The ink stays centred
# where it was (y 500), and the faces size the arrow as if it were still
# HP10_ARROW_FIT units tall, so the head keeps its size.
HP10_ARROW = '\uE124'
HP10_ARROW_FIT = 1000
_HP10_TAIL = 250                                   # the stem below the wings
_HP10_DY = 500 - (500 - _HP10_TAIL + 1000) // 2    # keeps the ink's centre at 500
_HP10_ARROW_OUTER = [(x, y + _HP10_DY) for x, y in
                     [(0, 500), (300, 500), (300, 500 - _HP10_TAIL), (900, 500 - _HP10_TAIL),
                      (900, 500), (1200, 500), (600, 1000)]]
_HP10_ARROW_HOLE = [(x, y + _HP10_DY) for x, y in
                    [(600, 812), (913, 584), (770, 584), (770, 630 - _HP10_TAIL),
                     (430, 630 - _HP10_TAIL), (430, 584), (287, 584)]]

# Two open triangles back to back, ◁▷, before each of the Stress Pac SODER overlay's
# legends (hp41.org's image of the overlay): one glyph, as the card
# sets the two backs a hair apart, closer than two glyphs' side bearings. Measured on
# the image, against the 14.5 px capitals of the K after it: each triangle 12.6 px wide
# and 11.3 px high, 1.9 px above the baseline, its strokes 1.2 px, the backs 0.6 px
# apart. In keycap units (KEYCAP_CAP for the capitals): the outline, and the same
# triangle shrunk about its incentre by the stroke (the hole, wound the other way).
def _open_triangle(apex, back_x, y0, y1, stroke):
    """An open (outlined) triangle with its apex at apex and a vertical back at back_x
    from y0 to y1: two contours, the outline clockwise, the hole counterclockwise."""
    pts = [apex, (back_x, y1), (back_x, y0)]
    a, b, c = (((pts[1][0] - pts[2][0]) ** 2 + (pts[1][1] - pts[2][1]) ** 2) ** 0.5,
               ((pts[0][0] - pts[2][0]) ** 2 + (pts[0][1] - pts[2][1]) ** 2) ** 0.5,
               ((pts[0][0] - pts[1][0]) ** 2 + (pts[0][1] - pts[1][1]) ** 2) ** 0.5)
    ix = (a * pts[0][0] + b * pts[1][0] + c * pts[2][0]) / (a + b + c)
    iy = (a * pts[0][1] + b * pts[1][1] + c * pts[2][1]) / (a + b + c)
    area2 = abs((pts[1][0] - pts[0][0]) * (pts[2][1] - pts[0][1]) - (pts[2][0] - pts[0][0]) * (pts[1][1] - pts[0][1]))
    k = 1 - stroke / (area2 / (a + b + c))          # the inradius less the stroke, over the inradius
    hole = [(round(ix + (x - ix) * k), round(iy + (y - iy) * k)) for x, y in pts]

    def wound(poly, clockwise):
        area = sum(xa * yb - xb * ya for (xa, ya), (xb, yb) in zip(poly, poly[1:] + poly[:1]))
        return poly if (area < 0) == clockwise else poly[::-1]
    return [_contour(wound([(round(x), round(y)) for x, y in pts], True)), _contour(wound(hole, False))]


_TRI_U = KEYCAP_CAP / 14.5
_TRI_W, _TRI_Y0, _TRI_Y1, _TRI_STROKE = 12.6 * _TRI_U, 1.9 * _TRI_U, 13.2 * _TRI_U, 1.2 * _TRI_U
_TRI_GAP = 0.6 * _TRI_U
OPEN_TRIANGLES = '\uE125'
_OPEN_TRIANGLES = (_open_triangle((0, (_TRI_Y0 + _TRI_Y1) / 2), _TRI_W, _TRI_Y0, _TRI_Y1, _TRI_STROKE) +
                   _open_triangle((2 * _TRI_W + _TRI_GAP, (_TRI_Y0 + _TRI_Y1) / 2), _TRI_W + _TRI_GAP,
                                  _TRI_Y0, _TRI_Y1, _TRI_STROKE))

# The two small filled triangles back to back after a to e on the WARP Core overlay (drawn
# beside the letters, they ran into them; as one glyph the letter and
# its triangles are one legend). Measured on hp41.org's image against the 9 px capitals of
# its legends, in 14.5 px capital units: each 8.0 wide and 5.6 high, centered on the
# lowercase letters' x-height (2.45 to 8.05 above the baseline), the backs 1.4 apart.
FILLED_TRIANGLES = '\uE128'
_FTRI_W, _FTRI_Y0, _FTRI_Y1, _FTRI_GAP = 8.0 * _TRI_U, 2.45 * _TRI_U, 8.05 * _TRI_U, 1.4 * _TRI_U


def _filled_triangle(apex, back_x, y0, y1):
    """A filled triangle with its apex at apex and a vertical back at back_x from y0 to y1, clockwise."""
    pts = [(round(apex[0]), round(apex[1])), (round(back_x), round(y1)), (round(back_x), round(y0))]
    area = sum(xa * yb - xb * ya for (xa, ya), (xb, yb) in zip(pts, pts[1:] + pts[:1]))
    return _contour(pts if area < 0 else pts[::-1])


_FILLED_TRIANGLES = [_filled_triangle((0, (_FTRI_Y0 + _FTRI_Y1) / 2), _FTRI_W, _FTRI_Y0, _FTRI_Y1),
                     _filled_triangle((2 * _FTRI_W + _FTRI_GAP, (_FTRI_Y0 + _FTRI_Y1) / 2), _FTRI_W + _FTRI_GAP,
                                      _FTRI_Y0, _FTRI_Y1)]

# The four display characters above the top row of the ZENROM User Alpha Keyboard overlay
# (compared with the photograph), the 41's starburst segments as the card prints
# them, measured on its photograph against the 62 px capitals of ESC above them, y up from
# the baseline: a top bar, the stem down to the middle, the middle bar (the last only), and
# the two lower diagonals (the second the left only, the first neither, its bar shorter);
# strokes 6 px. The fifth, over D (ESC), is the fourth (over E, CHR) without the middle bar's right
# arm (it was drawn as the fourth).
STARBURST = ('\uE129', '\uE12A', '\uE12B', '\uE12C', '\uE12F')


def _starburst(n):
    bar = (20, 47, 40, 47, 6) if n == 0 else (10, 47, 50, 47, 6)
    strokes = [bar, (30, 50, 30, 24, 6)]
    if n == 3:
        strokes.append((2, 24, 58, 24, 6))
    if n == 4:      # the middle bar's left arm only
        strokes.append((2, 24, 30, 24, 6))
    if n >= 1:
        strokes.append((30, 26, 3, 0, 6))
    if n >= 2:
        strokes.append((30, 26, 57, 0, 6))
    return _drawn(strokes, [], px_cap=62)


# The append sign ⊢ after g on the same overlay, which no font here has: a stem as high as
# the capitals and a bar to its right a little above their middle, measured against the
# same 62 px capitals; strokes 6 px.
APPEND = '\uE12D'
_APPEND = _drawn([(3, 0, 3, 62, 6), (3, 36, 36, 36, 6)], [], px_cap=62)


# The measured-angle sign ∡ of the Structural-Stress SIMPLE and VECTOR overlays and the
# Survey Pac TRAV overlay (it was drawn as lines beside letters the
# fit moves, so it overlapped them), measured on hp41.org's image of SIMPLE (x→∡ under
# key 12), y up from the baseline, against 14.5 px capitals: a base 17.6 px long, a side
# rising at 45 degrees to 14.3 px, and an arc of radius 15.2 about their vertex from 11
# degrees below the base to 57 degrees, past the side; strokes 1.3, 1.7 and 1.5 px.
ANGLE = '\uE127'


def _angle_strokes():
    import math
    arc = [(15.2 * math.cos(math.radians(a)), 15.2 * math.sin(math.radians(a)))
           for a in [-11 + 68 * i / 8 for i in range(9)]]
    return ([(0, 0.4, 17.6, 0.4, 1.3), (0.4, 0, 14.3, 14.3, 1.7)] +
            [(x0, y0, x1, y1, 1.5) for (x0, y0), (x1, y1) in zip(arc, arc[1:])])


BATTERY_STAR = '\uE157'


def _battery_star():
    # Six straight-ended spokes like the HP-71B's asterisk. The top and
    # bottom tips coincide with the cap line and the baseline. The Voyager
    # glyph is slightly narrower than it is tall.
    from math import cos, radians, sin
    points = []
    for angle in range(90, 450, 60):
        for delta, radius in ((-8, 1), (8, 1), (30, 0.23)):
            a = radians(angle + delta)
            points.append((radius * cos(a), radius * sin(a)))
    lo, hi = min(y for _, y in points), max(y for _, y in points)
    width = 2 * max(x for x, _ in points)
    return [_contour([(round(0.875 * x * KEYCAP_CAP / width), round((y-lo) * KEYCAP_CAP / (hi - lo)))
                      for x, y in reversed(points)])]


DRAWN = {
    ord(BATTERY_STAR): (_battery_star(), '*'),
    ord(OPEN_TRIANGLES): (_OPEN_TRIANGLES, '◁▷'),
    ord(FILLED_TRIANGLES): (_FILLED_TRIANGLES, '◂▸'),
    ord(STARBURST[0]): (_starburst(0), '⊤'),
    ord(STARBURST[1]): (_starburst(1), '⊤⟋'),
    ord(STARBURST[2]): (_starburst(2), '⊤人'),
    ord(STARBURST[3]): (_starburst(3), '天'),
    ord(STARBURST[4]): (_starburst(4), '天⟨'),
    ord(APPEND): (_APPEND, '⊢'),
    ord(ANGLE): (_drawn(_angle_strokes(), [], px_cap=14.5), '∡'),
    ord(HP10_ARROW): ([_contour(_HP10_ARROW_OUTER[::-1]), _contour(_HP10_ARROW_HOLE[::-1])], '⇧'),
    0xE116: ([_contour(_LE_CHEVRON), _contour(_LE_BAR)], '≤'),
    0xE11A: ([_contour(_mirror(_LE_CHEVRON)), _contour(_mirror(_LE_BAR))], '≥'),
    0xE120: (_drawn([(0, 40, -19, 17, 6), (0, 40, 19, 17, 6)], [(-3, 0, 3, 38)]), '↑'),
    0xE121: (_drawn([(26, 31, 15, 40, 5.5), (0, 6, 11, -3, 5.5)], [(0, 27.5, 27, 34.5), (-1, 2.5, 26, 9.5)]), '⇄'),
}
MEANING.update({cp: v[1] for cp, v in DRAWN.items()})


# The cards' logo is the card emblem, the fields outlined (it was the
# Spice emblem, the fields filled, before).
LOGO_EMBLEM = 'card'


def _logo_bounds():
    import hp_logo
    return hp_logo.artwork(LOGO_EMBLEM)[1]


def _draw_logo(pen, cap_height):
    """the card emblem (its two fields outlined, the stroke as
    filled outlines, tools/hp_logo.py, and the filled h and p, in one ink), as
    tall as the cap height, standing on the baseline; returns the advance width.
    The SVG's y runs down: flipped, its outlines turn clockwise, as TrueType's do."""
    import hp_logo
    from fontTools.pens.cu2quPen import Cu2QuPen
    from fontTools.pens.transformPen import TransformPen
    paths, (x0, y0, x1, y1) = hp_logo.artwork(LOGO_EMBLEM)
    s = cap_height / (y1 - y0)
    tp = Cu2QuPen(TransformPen(pen, (s, 0, 0, -s, SIDE - x0 * s, y1 * s)), 1.0)
    for path in paths:
        for op, args in path:
            getattr(tp, op)(*args)
    return round((x1 - x0) * s) + 2 * SIDE


def _checked(name):
    from fontTools.ttLib import TTFont
    path = FONTS / name
    if not path.is_file():
        raise SystemExit(f'{path}: missing. It is not in the source archive (tools/source_policy.py); '
                         'regenerating faces that use it needs a local copy.')
    if hashlib.sha256(path.read_bytes()).hexdigest() != SOURCES[name]:
        raise SystemExit(f'{path}: not the file recorded in SHA256SUMS')
    return TTFont(path)


def _contours(font, ch, indices):
    """The recorded drawing operations of the chosen contours."""
    from fontTools.pens.recordingPen import DecomposingRecordingPen
    gs = font.getGlyphSet()
    rec = DecomposingRecordingPen(gs)
    gs[font.getBestCmap()[ord(ch)]].draw(rec)
    out, cur = [], []
    for op, args in rec.value:
        cur.append((op, args))
        if op in ('closePath', 'endPath'):
            out.append(cur)
            cur = []
    return [out[i] for i in indices]


def _bounds(contours):
    pts = [p for c in contours for op, args in c for p in args]
    return min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)


def _grow(contours):
    """Contours scaled about their bottom left corner to the keycap lettering's cap height."""
    x0, y0, _, y1 = _bounds(contours)
    s = KEYCAP_CAP / (y1 - y0)
    return [[(op, [(x0 + (x - x0) * s, y0 + (y - y0) * s) for x, y in args]) for op, args in c] for c in contours]


def add_glyphs(font, codepoints, cap_height):
    """Add the private-use glyphs to a TTFont (glyf outlines), scaled from the
    keycap lettering to cap_height units."""
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    from fontTools.pens.transformPen import TransformPen
    from fontTools.pens.cu2quPen import Cu2QuPen
    sources, order = {}, font.getGlyphOrder()
    glyf, hmtx = font['glyf'], font['hmtx']
    scale = cap_height / KEYCAP_CAP
    for cp in sorted(codepoints):
        name = 'uni%04X' % cp
        pen = TTGlyphPen(None)
        if cp in LOGOS:
            width = _draw_logo(pen, cap_height)
        else:
            parts = []
            if cp in KEYCAP:
                fname, ch, indices = KEYCAP[cp][:3]
                parts = [(fname, ch, indices, 0)]
            elif cp in COMPOSED:
                parts = [p + (0,) if len(p) == 3 else p for p in COMPOSED[cp][0]]
            contours = list(DRAWN[cp][0]) if cp in DRAWN else []
            for fname, ch, indices, dy in parts:
                src = sources.setdefault(fname, _checked(fname))
                got = _contours(src, ch, indices)
                if contours:
                    # A composed accent: centre it over what is already there.
                    bx0, _, bx1, _ = _bounds(contours)
                    ax0, _, ax1, _ = _bounds(got)
                    dx = (bx0 + bx1) / 2 - (ax0 + ax1) / 2
                    got = [[(op, [(x + dx, y + dy) for x, y in args]) for op, args in c] for c in got]
                contours += got
            if cp in RAISE:   # some of the glyph's own contours higher, in place horizontally
                src = sources[KEYCAP[cp][0]]
                contours = [[(op, [(x, y + RAISE[cp].get(i, 0)) for x, y in args]) for op, args in c]
                            for i in KEYCAP[cp][2] for c in _contours(src, KEYCAP[cp][1], [i])]
            if cp in KEYCAP and KEYCAP[cp][4:] == ('rotate90',):
                # The chevrons of U+E102 turned to point along the R (the
                # 67's keys): (x, y) -> (-y, x) keeps their winding.
                # The rotation makes the source's x the new y, which sits far
                # above the cap; the arrow is re-centred on the band the
                # regular arrows occupy (E109 spans y -8..1410, centre 701).
                contours = [[(op, [(-y, x) for x, y in args]) for op, args in c] for c in contours]
                _, ry0, _, ry1 = _bounds(contours)
                dy = 701 - (ry0 + ry1) / 2
                contours = [[(op, [(x, y + dy) for x, y in args]) for op, args in c] for c in contours]
            if cp in GROWN:
                contours = _grow(contours)
            x0, _, x1, _ = _bounds(contours)
            if cp in KEYCAP and KEYCAP[cp][4:] == ('mirror',):
                from fontTools.pens.reverseContourPen import ReverseContourPen
                tp = TransformPen(ReverseContourPen(pen), (-scale, 0, 0, scale, SIDE + x1 * scale, 0))
            else:
                tp = TransformPen(pen, (scale, 0, 0, scale, SIDE - x0 * scale, 0))
            for c in contours:
                for op, args in c:
                    getattr(tp, op)(*args)
            width = round((x1 - x0) * scale) + 2 * SIDE
        glyf.glyphs[name] = pen.glyph()
        glyf.glyphs[name].recalcBounds(glyf)
        hmtx.metrics[name] = (width, glyf.glyphs[name].xMin if glyf.glyphs[name].numberOfContours else 0)
        if name not in order:
            order.append(name)
        for table in font['cmap'].tables:
            if table.isUnicode():
                table.cmap[cp] = name
    font.setGlyphOrder(order)
    glyf.glyphOrder = order
    if 'post' in font and font['post'].formatType == 2.0:
        font['post'].extraNames = []
        font['post'].mapping = {}
    return font


_WIDTHS = {}


def advance_units(cp, cap_height):
    """Advance width (font units) of an added glyph, as add_glyphs makes it."""
    key = (cp, cap_height)
    if key not in _WIDTHS:
        from fontTools.ttLib import TTFont
        if cp in LOGOS:
            x0, y0, x1, y1 = _logo_bounds()
            _WIDTHS[key] = round((x1 - x0) * cap_height / (y1 - y0)) + 2 * SIDE
        else:
            parts = [KEYCAP[cp][:3]] if cp in KEYCAP else [p[:3] for p in COMPOSED[cp][0]] if cp in COMPOSED else []
            contours = list(DRAWN[cp][0]) if cp in DRAWN else []
            for fname, ch, indices in parts:
                contours += _contours(_checked(fname), ch, indices)
            if cp in KEYCAP and KEYCAP[cp][4:] == ('rotate90',):
                contours = [[(op, [(-y, x) for x, y in args]) for op, args in c] for c in contours]
            if cp in GROWN:
                contours = _grow(contours)
            x0, _, x1, _ = _bounds(contours)
            _WIDTHS[key] = round((x1 - x0) * cap_height / KEYCAP_CAP) + 2 * SIDE
    return _WIDTHS[key]


# Legend text -> keycap code points. Whole sequences first, then single characters.
WHOLE = {'◁▷': OPEN_TRIANGLES, '◂▸': FILLED_TRIANGLES, 'ȳ': '\uE126', 'y\u0304': '\uE126', '∫ʸₓ': '\uE10F', '√x': '\uE105', 'x̄': '\uE10D', 'ŷ': '\uE10E', 'x̂': '\uE110'}
GLYPH = {'∡': ANGLE, '≷': '\uE102', 'Σ': '\uE106', '/': '\uE107', '→': '\uE108', '↑': '\uE109',
         '↓': '\uE10A', '←': '\uE111', 'x': '\uE103', 'y': '\uE104', '≤': '\uE116',
         '≥': '\uE11A'}
# A key whose whole legend is an arithmetic operator (the Voyagers' ÷ × − +),
# in the key-sized operator shapes.
OPERATOR = {'÷': '\uE112', '+': '\uE113', '−': '\uE114', '×': '\uE115'}
# The 67's R↑/R↓: the x≷y chevrons rotated, not the regular arrows.
GLYPH_ARROWS = {'↑': '\uE122', '↓': '\uE123'}


def encode(legend):
    """A key legend in keycap symbols: the variables x and y, the exchange
    and filled-triangle arrows, sqrt, Sigma, the wide slash, x-bar and the
    hats; I is the serifed variable when it stands alone or after the
    exchange arrows (x≷I, RC I). Super- and subscripts are left as they are."""
    if legend in ('<', '>'):                     # 16C STO/RCL: tailless arrows
        return '\uE100' if legend == '<' else '\uE101'
    if legend == '←':                            # 15C back-arrow key: the long arrow
        return '\uE10B'
    out, i = '', 0
    while i < len(legend):
        for whole, cp in WHOLE.items():
            if legend.startswith(whole, i):
                out, i = out + cp, i + len(whole)
                break
        else:
            c = legend[i]
            alone = (i == 0 or legend[i - 1] in ' ≷') and (i + 1 == len(legend) or legend[i + 1] == ' ')
            out += '\uE10C' if c == 'I' and alone else GLYPH.get(c, c)
            i += 1
    return out


def decode(text):
    """A face string with keycap characters, as the legend it prints."""
    return ''.join(MEANING.get(ord(c), c) for c in text)
