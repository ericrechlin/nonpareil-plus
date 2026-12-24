# SPDX-License-Identifier: GPL-2.0-or-later
"""Vector LCD shared by the Voyager faces, in rectified bezel coordinates."""
import math

import face_fonts
from keycap_glyphs import BATTERY_STAR

MODELS = ('10c', '11c', '12c', '15c', '16c')
OPENING = (2861, 606)
DIGIT_COUNT = 11
PITCH = 252.56
ROW_X, ROW_Y = 292 - PITCH, 112
CELL_HEIGHT = 295
INK_TOP, INK_BOTTOM = 122, 514
SIGN = 'j'

# The outlines are in rectified bezel units, relative to one digit.
# Each tuple of control points makes a short Bézier join between straight
# runs. The inside bends of a, b, c and d are part of the outline.
JOINED_OUTLINES = {
    'a': [
        (28.02, 0.58),
        (138.23, 0.58),
        ((141.15, 0.58), (142.67, 3.02), (140.81, 5.17)),
        (110.77, 36.6),
        ((109.94, 37.52), (108.87, 37.52)),
        (65.25, 37.52),
        ((58.0, 37.52), (56.28, 39.67), (54.22, 39.67)),
        ((52.16, 39.67), (50.03, 39.18), (49.63, 38.73)),
        (19.92, 5.14),
        ((18.85, 4.02), (22.46, 2.0)),
        ((24.85, 0.58), (28.02, 0.58)),
    ],
    'b': [
        (149.35, 7.82),
        ((150.08, 7.03), (150.81, 7.97)),
        ((154.47, 12.21), (154.17, 15.48), (153.86, 19.38)),
        (147.34, 98.82),
        ((147.22, 100.23), (146.05, 100.97)),
        (137.76, 106.53),
        ((136.52, 107.35), (135.3, 106.53)),
        (113.99, 92.94),
        ((113.11, 92.38), (113.2, 91.07)),
        (116.19, 52.25),
        ((116.58, 47.57), (114.58, 45.42), (115.26, 44.15)),
        ((115.45, 43.67), (116.14, 42.96)),
    ],
    'c': [
        (134.03, 122.96),
        ((135.59, 122.05), (137.06, 123.03)),
        (143.54, 127.79),
        ((144.86, 128.74), (144.52, 131.05)),
        (131.42, 227.71),
        ((131.03, 230.65), (128.5, 228.98)),
        (99.7, 201.76),
        ((97.56, 199.72), (97.87, 196.64), (98.9, 195.23)),
        ((100.39, 193.16), (100.73, 193.27), (101.26, 192.11)),
        ((101.7, 191.13), (101.91, 187.92)),
        (108.43, 138.98),
        ((108.68, 137.42), (109.97, 136.71)),
    ],
    'd': [
        (39.53, 198.16),
        ((40.87, 196.72), (41.87, 197.18)),
        ((44.7, 198.55), (47.62, 199.55), (50.99, 199.55)),
        (88.68, 199.55),
        ((89.95, 199.55), (91.13, 201.01)),
        (118.5, 232.39),
        ((120.45, 234.62), (118.06, 236.57), (116.31, 236.57)),
        (15.09, 236.57),
        ((9.0, 236.57), (4.46, 234.51), (7.63, 231.19)),
    ],
    'e': [
        (17.24, 120.13),
        ((18.65, 119.28), (20.21, 120.16)),
        (37.7, 130.52),
        ((39.27, 131.44), (39.18, 133.98)),
        (37.64, 189.26),
        ((37.59, 190.5), (36.26, 191.9)),
        (12.61, 215.79),
        ((7.46, 220.93), (3.54, 221.91)),
        ((2.13, 222.27), (2.2, 220.71)),
        (5.17, 131.47),
        ((5.27, 128.23), (7.39, 126.89)),
    ],
    'i': [
        (167.63, 239.97),
        ((168.51, 237.95), (170.78, 239.72)),
        ((176.09, 243.53), (179.46, 245.76), (183.85, 245.76)),
        (196.7, 245.76),
        ((200.33, 245.76), (199.28, 247.74), (197.19, 249.95)),
        (165.69, 278.47),
        ((162.37, 281.5), (157.3, 281.69), (154.95, 278.62)),
        ((153.15, 276.4), (154.5, 272.45)),
    ],
}

# Intersections and circular fillet radii for the remaining pieces.
FILLETED_OUTLINES = {
    'f': (
        ((16.71, 11.34), (48.42, 47.89), (44.81, 88.48), (19.1, 104.81), (8.85, 98.44)),
        (2.72, 2.49, 4.24, 2.52, 3.22),
    ),
    'g': (
        ((47.38, 94.62), (105.52, 94.62), (133.22, 114.69),
         (106.06, 131.8), (48.25, 130.5), (19.8, 112.39)),
        (2.6, 5.01, 2.47, 3.91, 2.74, 2.43),
    ),
    'h': (
        ((172.91, 193.98), (217.11, 193.98), (213.1, 238.48), (168.9, 238.48)),
        (14.14, 13.65, 14.14, 14.14),
    ),
}


def rounded_polygon(corners, radii):
    """Circular fillets tangent to both edges at each corner."""
    for i, ((x, y), radius) in enumerate(zip(corners, radii)):
        def direction(neighbour):
            dx, dy = neighbour[0] - x, neighbour[1] - y
            length = math.hypot(dx, dy)
            return dx / length, dy / length

        ux, uy = direction(corners[i - 1])
        vx, vy = direction(corners[(i + 1) % len(corners)])
        half = math.acos(max(-1, min(1, ux*vx + uy*vy))) / 2
        distance = radius / math.sin(2*half)
        cx, cy = x + (ux + vx)*distance, y + (uy + vy)*distance
        tangent = radius / math.tan(half)
        start = math.atan2(y + uy*tangent - cy, x + ux*tangent - cx)
        end = math.atan2(y + vy*tangent - cy, x + vx*tangent - cx)
        sweep = math.remainder(end - start, math.tau)
        # At 4096 px across the calculator, even the point's larger
        # fillets have under 0.04 px of chord error at ten degrees.
        steps = math.ceil(abs(sweep) / (math.pi / 18))
        for j in range(steps + 1):
            angle = start + sweep * j / steps
            yield cx + radius*math.cos(angle), cy + radius*math.sin(angle)


def bezier(*points):
    """Flatten each short curved join to the face format's polygon."""
    for i in range(8):
        t = i / 7
        u = 1 - t
        weights = (u*u, 2*u*t, t*t) if len(points) == 3 else (u**3, 3*u*u*t, 3*u*t*t, t**3)
        yield tuple(sum(weight*value for weight, value in zip(weights, axis)) for axis in zip(*points))


def joined_outline(commands):
    points = []
    for command in commands:
        if isinstance(command[0], tuple):
            points.extend(list(bezier(points[-1], *command))[1:])
        else:
            points.append(command)
    return points[:-1] if points[-1] == points[0] else points


def segments():
    outlines = {}
    for name in 'abcdefghi':
        if name in FILLETED_OUTLINES:
            corners, radii = FILLETED_OUTLINES[name]
            outlines[name] = list(rounded_polygon(corners, radii))
        else:
            outlines[name] = joined_outline(JOINED_OUTLINES[name])
    offset = 123.45 - ROW_Y
    outlines = {name: [(x, y + offset) for x, y in polygon] for name, polygon in outlines.items()}
    # Preserve the sign's bezel margin and match the common LCD slant.
    outlines[SIGN] = [(x - ROW_X, y - ROW_Y) for x, y in
                      ((117.37, 210), (226.7, 210), (223.33, 247), (114, 247))]
    return outlines


def fit(opening):
    """Fit the artwork to the opening's width, allowing headroom for the ink."""
    x, y, w, h = opening
    ink_height = INK_BOTTOM - INK_TOP
    width_scale = w / OPENING[0]
    height_scale = 0.8 * h / ink_height
    scale = min(width_scale, height_scale)
    above = 19 / 36 if width_scale <= height_scale else 0.5
    return (x + (w - OPENING[0] * scale) / 2,
            y + above * (h - ink_height * scale) - INK_TOP * scale, scale)


def annunciators():
    # All words use one em, baseline and Heros Book advance metrics. G is
    # independently driven. Place RAD at the position it has within GRAD.
    size = 94
    baseline = 493
    _, em, cap = face_fonts.metrics('book')
    mid_y = baseline - cap / em * size / 2
    bounds = [(1, 116, 178, BATTERY_STAR), (2, 409, 665, 'USER'), (3, 831, 854, 'f'),
              (4, 1000, 1041, 'g'), (5, 1139, 1427, 'BEGIN'), (6, 1640, 1911, 'GRAD'),
              (8, 1977, 2206, 'D.MY'), (9, 2328, 2385, 'C'), (10, 2505, 2780, 'PRGM')]
    advance = lambda text: face_fonts.advance(text, size, 'book')
    for index, left, right, text in bounds:
        # Centre the ink, which can have asymmetric side bearings (e.g. f).
        ink_left = face_fonts.ink(text[0], 'book')[0] * size
        ink_right = advance(text[:-1]) + face_fonts.ink(text[-1], 'book')[2] * size
        x = (left + right - ink_left - ink_right) / 2
        height = 83
        y = mid_y - height / 2
        if text == 'GRAD':
            width = advance('G')
            yield 6, x, y, width, height, size, 'G'
            yield 7, x + width, y, advance('RAD'), height, size, 'RAD'
        else:
            yield index, x, y, advance(text), height, size, text


def display_art(opening):
    """Emit the live artwork for a face with the given glass opening."""
    ox, oy, scale = fit(opening)

    def numbers(values):
        return ' '.join(f'{value:.3f}'.rstrip('0').rstrip('.') for value in values)

    yield f'digits {DIGIT_COUNT} ' + numbers((ox + ROW_X*scale, oy + ROW_Y*scale,
                                              PITCH*scale, CELL_HEIGHT*scale))
    for name, points in segments().items():
        yield f'segment {name} ' + numbers(value*scale for xy in points for value in xy)
    yield f'sign {SIGN}'
    for index, x, y, w, h, size, text in annunciators():
        placement = (ox + x*scale, oy + y*scale, w*scale, h*scale, size*scale)
        yield f'annunciator {index} {numbers(placement)} book "{text}"'
