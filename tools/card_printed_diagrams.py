# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the measured components of printed magnetic cards.

Positions use a 1000 × 155 view of the card. Strokes and symbols are constructed
from measurements of the printed figures. Text stays in the card's typeface.
"""

import math

# Move the baseline and artwork below the template's top gap into the real-card frame.
LIFT = 1000 / 6.19 - 1000 / 6.45


class Diagram:
    def __init__(self, row='title', color='white'):
        self.row = row
        self.color = color
        self.commands = []
        self.labels = []

    def polygon(self, points, hole=False):
        points = list(points)
        a = sum(x * v - y * u for (x, y), (u, v) in zip(points, points[1:] + points[:1]))
        if (a < 0) != hole:
            points.reverse()
        output = [f'{round(x * 10)} {round((y + LIFT) * 10)}' for x, y in points]
        self.commands.append(f'M {output[0]} L {" ".join(output[1:])} Z')

    def stroke(self, points, width, closed=False):
        pts = list(points)
        if closed:
            # Join the strips at each corner. A bevel preserves the stroke
            # width even at the very shallow tip of a triangular section.
            joins = []
            for a, b in zip(pts, pts[1:] + pts[:1]):
                x, y = a
                dx, dy = b[0] - x, b[1] - y
                scale = width / (2 * math.hypot(dx, dy))
                u, v = -dy * scale, dx * scale
                left = (x + u, y + v), (b[0] + u, b[1] + v)
                right = (x - u, y - v), (b[0] - u, b[1] - v)
                self.polygon([left[0], left[1], right[1], right[0]])
                joins.append((left, right))
            for point, previous, following in zip(pts, joins[-1:] + joins[:-1], joins):
                for old, new in zip(previous, following):
                    self.polygon([point, old[1], new[0]])
            return
        normals = []
        for (x, y), (u, v) in zip(pts, pts[1:]):
            length = math.hypot(u - x, v - y)
            normals.append((-(v - y) / length, (u - x) / length))
        before, after = normals[:1] + normals, normals + normals[-1:]
        offsets = []
        for (u, v), (x, y) in zip(before, after):
            scale = width / (2 * max(.45, 1 + u*x + v*y))
            offsets.append(((u+x)*scale, (v+y)*scale))
        sides = [[(x + sign*u, y + sign*v) for (x, y), (u, v) in zip(pts, offsets)]
                 for sign in (-1, 1)]
        self.polygon(sides[0] + sides[1][::-1])

    def ellipse(self, x, y, rx, ry, width=0):
        self.polygon(arc(x, y, rx, ry, 0, 360, 32))
        if width:
            self.polygon(arc(x, y, rx - width, ry - width, 0, 360, 32), hole=True)

    def arrow(self, a, b, width=1.4, size=4):
        dx, dy = b[0] - a[0], b[1] - a[1]
        length = math.hypot(dx, dy)
        ux, uy = dx / length, dy / length
        x, y = b[0] - size * ux, b[1] - size * uy
        self.stroke((a, (x, y)), width)
        self.polygon((b, (x - size * .48 * uy, y + size * .48 * ux),
                      (x + size * .48 * uy, y - size * .48 * ux)))

    def text(self, x, baseline, cap, value):
        self.labels.append(f'{self.color} {round(x * 10)} '
                           f'{round((baseline + LIFT) * 10)} {round(cap * 10)} {value}')

    def lines(self):
        path = [f'graphic: {self.row} {self.color} winding {" ".join(self.commands)}'] if self.commands else []
        attachment = 'graphic ' if path else ''
        return path + [f'legend: {attachment}{label}' for label in self.labels]


def arc(x, y, rx, ry, start, end, steps=14):
    count = steps if end - start == 360 else steps + 1
    return [(x + rx * math.cos(a), y + ry * math.sin(a))
            for a in (math.radians(start + (end - start) * i / steps) for i in range(count))]


def rectangle(x, y, w, h):
    return [(x, y), (x + w, y), (x + w, y + h), (x, y + h)]


def bezier(a, b, c, steps=12):
    return [((1-t)**2*a[0] + 2*t*(1-t)*b[0] + t*t*c[0],
             (1-t)**2*a[1] + 2*t*(1-t)*b[1] + t*t*c[1])
            for t in (i / steps for i in range(steps + 1))]


# Beam top centerlines and outline weights in the normalized scan frame.
# Load entries give the endpoints and the depth above the beam at each end.
# Moment entries give the center and radii of the arc.
BEAMS = {
    'CE1-07A': (((240, 42), (260, 42), (281, 42.6), (314, 47.3), (350, 57.4)),
                5.8, 2.2, (241, 278, 11, 11), 326, (294, 45.5, 10.8, 11.5), (365, 57, 18)),
    'CE1-08A': (((302, 48.7), (411, 49)), 5.5, 2.55,
                (338, 371, 12, 15), None, None, (437, 54, 19)),
    'CE1-09A': (((201, 47), (231, 51.6), (274, 55.2), (314, 52.5), (344, 47)),
                5.8, 2.25, (201, 344, 8.3, 8.1), 254, (291, 57, 9, 10.8), (365, 57, 18)),
    'CE1-10A': (((207, 46.1), (349, 46.1)), 4.8, 1.65,
                (249, 287, 9, 13), None, None, (379, 54, 19)),
    'CE1-11A': (((179, 47), (213, 51.5), (261, 55.8), (303, 53), (341, 46)),
                5.8, 1.75, (179, 341, 5.4, 5.1), 227, (285, 56, 9, 9.5), (365, 58, 18)),
    'CE1-12A': (((260, 48.6), (369, 48.6)), 5.8, 2.15,
                (296, 334, 10.3, 13.4), None, None, (410, 55, 19)),
    'CE1-13A': (((205, 49.5), (224, 54), (246, 55.2), (268, 53.8),
                 (300, 50.3), (318, 50.3), (346, 50.3)),
                5.6, 1.85, (205, 346, 5.5, 5.2), 242, (294, 56, 9.5, 9.2, -278), (366, 55, 18)),
    'CE1-14A': (((263, 49.1), (375, 49.3)), 5.5, 2.2,
                (300, 336, 11.5, 15), None, None, (412, 56, 19)),
    'ME1-05A': (((226, 46), (251, 46.6), (277, 48.2), (305, 51.7), (337, 57.8)),
                6.8, 1.65, (226, 263, 9, 10), 315, (281, 52, 9.5, 9.8), (350, 56, 18)),
    'ME1-06A': (((201, 48), (231, 51.1), (270, 53.4), (305, 51.6), (339, 47.5)),
                4.9, 1.7, (201, 339, 6.2, 6.3), 254, (286, 56.4, 8.5, 10.5), (376, 55, 18)),
    'ME1-07A': (((157, 50.1), (199, 54.6), (240, 57.2), (277, 54.8), (317, 49.6)),
                5.8, 1.7, (157, 317, 4.9, 5.3), 206, (259, 58.8, 9.3, 9.8), (347, 58, 18)),
    'ME1-08A': (((163, 45.8), (190, 49.6), (211, 50.4), (233, 47.9),
                 (263, 45.3), (284, 45.3), (307, 45.3)),
                5.8, 1.9, (163, 307, 5.8, 5.3), 198, (254, 52, 10.4, 9.5, -278), (354, 56, 18)),
}

# Left and right hatching as printed: signed rise from the outer tips to
# the spine, overall width, clear spine width, number, pitch and tooth width.
WALLS = {
    'CE1-07A': ((6.5, 12, 3.9, 5, 7.4, 3.8), None),
    'CE1-08A': ((-7.2, 13, 5, 4, 8.5, 4.9), None),
    'CE1-11A': ((6.3, 13, 4.3, 4, 6.9, 4), (6.3, 13, 4.3, 4, 6.9, 4)),
    'CE1-12A': ((6.7, 13, 4.7, 4, 7.1, 4.2), (-6.7, 12, 4.7, 4, 7.1, 4.2)),
    'CE1-13A': (None, (7, 13, 4.5, 4, 7.4, 4.1)),
    'CE1-14A': (None, (7.1, 13, 4.8, 4, 8.2, 4.5)),
    'ME1-05A': ((8.4, 17, 5.1, 4, 8.9, 4.9), None),
    'ME1-07A': ((7.2, 13, 4.7, 4, 8.2, 4.5), (7.2, 14, 4.7, 4, 8.2, 4.5)),
    'ME1-08A': (None, (7.2, 14, 4.7, 4, 8.3, 4.6)),
}
PINS = {
    'CE1-09A': (12, 10), 'CE1-10A': (8.5, 7.8), 'CE1-13A': (9.5, 9),
    'CE1-14A': (12, 10.5), 'ME1-06A': (10.7, 9), 'ME1-08A': (10.5, 9),
}


def fixed_wall(diag, x, y, direction, dimensions):
    rise, width, spine, teeth, pitch, thick = dimensions
    # Walk the entire outside edge before closing at the beam face.
    # Each notch terminates inside the spine, inside the same polygon.
    height = (teeth - 1) * pitch + thick
    inner_top = y - (height - rise) / 2
    outer, notch = x + direction * width, x + direction * spine
    outer_top = inner_top - rise
    notch_top = inner_top - rise * spine / width
    outline = [(x, inner_top), (outer, outer_top)]
    for i in range(teeth - 1):
        offset = i * pitch
        outline.extend(((outer, outer_top + offset + thick), (notch, notch_top + offset + thick),
                        (notch, notch_top + offset + pitch), (outer, outer_top + offset + pitch)))
    outline.extend(((outer, outer_top + height), (x, inner_top + height)))
    diag.polygon(outline)


def pin(diag, x, y, width, height):
    diag.polygon([(x, y), (x - width / 2, y + height), (x + width / 2, y + height)])


def moment_turn(diag, x, y, rx, ry, end=-258, above=False):
    start = 90 if above else -77
    points = arc(x, y, rx, ry, start, end, 32)
    width, head = (2.9, 7.8) if above else (1.65, 6.2)
    # Extend the head from the actual tangent at the foot of the arc.
    a = math.radians(end)
    dx, dy = rx * math.sin(a), -ry * math.cos(a)
    scale = math.hypot(dx, dy)
    ux, uy = dx / scale, dy / scale
    x, y = points[-1]
    base = (x - ux * .4, y - uy * .4)
    tip = (x + head * ux, y + head * uy)
    diag.stroke(points, width)
    half = head * .52
    diag.polygon([tip, (base[0] - half * uy, base[1] + half * ux),
                  (base[0] + half * uy, base[1] - half * ux)])


def beam(name):
    profile, depth, weight, load, force, moment, label = BEAMS[name]
    d = Diagram()
    x0, x1 = profile[0][0], profile[-1][0]
    # Hermite interpolation makes the measured spans smooth. A zero slope
    # at a change of direction or level span keeps the fixed end level.
    secants = [(v - y) / (u - x) for (x, y), (u, v) in zip(profile, profile[1:])]
    slopes = [secants[0]]
    slopes += [2 * a * b / (a + b) if a * b > 0 else 0 for a, b in zip(secants, secants[1:])]
    slopes.append(secants[-1])

    def pt(x, dy=0):
        i = next((i for i in range(len(profile)-1) if x <= profile[i+1][0]), len(profile)-2)
        a, y = profile[i]
        b, v = profile[i+1]
        t = (x-a)/(b-a)
        s = 1-t
        height = s*s*((1+2*t)*y + t*(b-a)*slopes[i]) + t*t*((3-2*t)*v - s*(b-a)*slopes[i+1])
        return x, height + dy

    # One continuous perimeter around the beam's open channel.
    half = weight / 2
    steps = [x0+(x1-x0)*i/40 for i in range(41)]
    exterior_x = [x0-half, *steps, x1+half]
    inner_x = [x0+half, *steps[1:-1], x1-half]
    d.polygon([pt(x, -half) for x in exterior_x] + [pt(x, depth+half) for x in reversed(exterior_x)])
    d.polygon([pt(x, half) for x in inner_x] + [pt(x, depth-half) for x in reversed(inner_x)], hole=True)
    for x, wall, direction in zip((x0, x1), WALLS.get(name, (None, None)), (-1, 1)):
        if wall:
            fixed_wall(d, x, pt(x, depth/2)[1], direction, wall)
        elif name in PINS and (name not in WALLS or direction < 0):
            pin(d, x, pt(x, depth)[1], *PINS[name])
    a, b, da, db = load
    a, b = max(x0, a), min(x1, b)
    inset_left = 3.0 if a == x0 and name in PINS else 0
    inset_right = 3.0 if b == x1 and name in PINS and name not in WALLS else 0

    def roof(x):
        t = (x-a) / (b-a)
        return x + inset_left * (1-t) - inset_right * t, pt(x)[1] - (da + (db-da) * t)

    d.stroke([pt(a)] + [roof(a+(b-a)*i/32) for i in range(33)] + [pt(b)], max(1.9, weight))
    lean_left = name in {'CE1-09A', 'CE1-11A', 'ME1-05A', 'ME1-06A', 'ME1-07A'}
    n = max(1, round((b-a)/6))
    for i in range(n):
        t = a + (b-a)*i/n
        u = t + (b-a)*.8/n
        d.stroke([pt(u if lean_left else t), roof(t if lean_left else u)], max(1.65, weight))
    if force is not None:
        x, y = roof(force) if a <= force <= b else pt(force)
        d.arrow((x, y-24), (x, y-2), 1.65, 6.5)
    if moment is not None:
        moment_turn(d, *moment)
    d.text(*label, 'R_{6}, R_{7}, R_{8}, R_{9}')
    return d.lines()


def stress(name):
    d = Diagram(color='black')
    a, b = 140, 294
    clearance = 2.5 if name == 'SA1-21A4' else 0
    y = {'SA1-21A1': 46.1, 'SA1-21A3': 58, 'SA1-21A4': 44.7}[name] - clearance
    wall_y = 49.8 if name == 'SA1-21A3' else 50.8
    fixed_wall(d, a, wall_y - clearance, -1, (-8.7, 17, 4.4, 5, 10.4, 4.7))
    pin(d, b, y+2.7, 15, 13.6)
    d.stroke([(a, y), (b, y)], 5.2)
    if name == 'SA1-21A3':
        d.stroke([(a, 40), (b, 40), (b, y)], 4)
        for x in range(a+2, b, 14):
            d.stroke([(x, y-1), (min(b, x+17), 41)], 3.8)
    else:
        d.text(386, 64, 20.5, 'x⩽a')
        if name == 'SA1-21A1':
            d.arrow((220, 26), (220, 39), 2.6, 8)
        else:
            d.ellipse(234, y, 5, 4.6)
            moment_turn(d, 234, y, 14.3, 14, end=-107, above=True)
    return d.lines()


def sections():
    d = Diagram('f A', 'gold')
    d.stroke(rectangle(116, 90, 60, 15), 2, closed=True)
    e = Diagram('f B', 'gold')
    e.stroke([(274, 106), (285, 88), (358, 106)], 2.2, closed=True)
    f = Diagram('f C', 'gold')
    f.ellipse(487, 98, 17, 8.5, 2)
    g = Diagram('f D', 'gold')
    g.ellipse(658, 98, 10, 10, 2.2)
    h = Diagram('f E', 'gold')
    h.ellipse(829, 98, 11, 11, 2.1)
    h.ellipse(829, 98, 5.2, 5.2, 2)
    return [line for drawing in (d, e, f, g, h) for line in drawing.lines()]


def circuit_part(d, kind, x, y, vertical=False, scale=1):
    def point(u, v=0):
        return (x + v, y + u*scale) if vertical else (x + u*scale, y + v)

    if kind == 'resistor':
        d.stroke([point(-9), point(-6), point(-4.5, -2), point(-2, 2), point(0, -2),
                  point(2, 2), point(4.5, -2), point(6), point(9)], 1.8)
    elif kind == 'coil':
        width = 1.65
        for u in (-4.2, 0, 4.2):
            d.stroke([point(u + 2.1 * math.cos(a), -3.9 * math.sin(a))
                      for a in (math.pi * i / 12 for i in range(12, -1, -1))], width)
        d.stroke([point(-9), point(-6.3)], width)
        d.stroke([point(6.3), point(9)], width)
        for u in (-6.3, -2.1, 2.1, 6.3):
            d.ellipse(*point(u), width/2, width/2)
    elif kind == 'capacitor':
        for sign in (-1, 1):
            d.stroke([point(sign*1.6, -4), point(sign*1.6, 4)], 1.8)
            d.stroke([point(sign*1.6), point(sign*9)], 1.8)
    else:
        raise ValueError(kind)


def terminal_row(d, x, x1, y, radius=2.5, rim=1.45):
    d.ellipse(x, y, radius, radius, rim)
    d.ellipse(x1, y, radius, radius, rim)
    # The wire joins the ring with some overlap, clear of the open center.
    return (x+radius-rim/2, y), (x1-radius+rim/2, y)


def network_transfer():
    lines = []
    circuits = (
        ('resistor', 294, 334, 85.3, 104, 123.6, 143.6),
        ('coil', 466, 507, 86, 104.7, 125.7, 141.7),
        ('capacitor', 638, 678, 84, 104, 125.3, 141.7),
        ('pair', 810, 849, 81.8, 105.8, 128, 142.8),
    )
    for i, (kind, x, x1, top, bottom, y, return_y) in enumerate(circuits):
        key = 'BCDE'[i]
        f, n = Diagram('f '+key, 'gold'), Diagram('n '+key)
        mid = (x+x1)/2
        for py in (top, bottom):
            f.stroke(terminal_row(f, x, x1, py), 1.8)
        if kind == 'pair':
            circuit_part(f, 'coil', mid, top+10, True, 2/3)
            f.stroke([(mid, top), (mid, top+4)], 1.8)
            f.stroke([(mid, top+16), (mid, bottom-5)], 1.8)
            # The lower plate ends at the bottom rail.
            f.stroke([(mid-4,bottom-5),(mid+4,bottom-5)], 1.8)
            f.stroke([(mid-4,bottom-2),(mid+4,bottom-2)], 1.8)
            f.stroke([(mid,bottom-2),(mid,bottom)], 1.8)
        else:
            circuit_part(f, kind, mid, (top+bottom)/2, True)
        left,right = terminal_row(n, x, x1, y)
        if kind == 'pair':
            for sy, component in ((y-5, 'coil'), (y+5, 'capacitor')):
                n.stroke([left,(mid-13,y),(mid-13,sy),(mid-9,sy)], 1.8)
                n.stroke([(mid+9,sy),(mid+13,sy),(mid+13,y),right], 1.8)
                circuit_part(n, component, mid, sy)
        else:
            n.stroke([left, (mid-9,y)], 1.8)
            n.stroke([(mid+9,y), right], 1.8)
            circuit_part(n,kind,mid,y)
        n.stroke(terminal_row(n,x,x1,return_y), 1.8)
        lines += f.lines() + n.lines()
    return lines


def matching(hp65=False):
    result = []
    circuits = ((438, 538, 474, 509), (613, 713, 682, 637)) if hp65 else (
        (443, 534, 469.1, 506.1), (614, 704, 678, 641.3))
    for i, (x, right_x, series, shunt) in enumerate(circuits):
        d = Diagram(f'n {"CD"[i]}', 'black' if hp65 else 'white')
        top, base = (92, 143) if hp65 else (99.7, 130.2)
        by = 124 if hp65 else 114.8
        bw, series_h, shunt_h = (29, 27, 27) if hp65 else (28.5, 19.2, 18.4)
        for bx, cy, bh, sub in ((series, top, series_h, 2), (shunt, by, shunt_h, 1)):
            d.stroke(rectangle(bx-bw/2, cy-bh/2, bw, bh), 2.2 if hp65 else 3.0, True)
            d.text(bx-9, cy+4, 10.6, f'X_{{{sub}}}')
        stroke = 1.8 if hp65 else 2.9
        radius, rim = (3.6, 1.45) if hp65 else (4.4, 2.7)
        left,right = terminal_row(d, x, right_x, top, radius, rim)
        d.stroke([left,(series-bw/2,top)], stroke)
        d.stroke([(series+bw/2,top),right], stroke)
        d.stroke(terminal_row(d,x,right_x,base,radius,rim), stroke)
        d.stroke([(shunt,top),(shunt,by-shunt_h/2)], stroke)
        d.stroke([(shunt,by+shunt_h/2),(shunt,base)], stroke)
        if hp65:
            d.text(x + (-6 if i else 10), 124, 10, 'S')
            d.text(right_x - (6 if i else 7), 124, 10, 'L')
        result += d.lines()
    return result


def ee2_smith_chart_markers():
    d = Diagram()
    for x in (335, 508):
        d.polygon(((x-9, 85), (x+9, 85), (x, 101)))
    return d.lines()


def amplifier_bias_registers():
    d = Diagram()
    d.text(80, 108, 19.2, 'Registers:  V_{CC}, ΔI_{CQ},T_{Amax},T_{Amin},T_{Jmax},')
    d.text(570, 108, 19.2, 'P_{D},I_{1},ΔV_{BE},V_{BE1N},V_{BE1X}')
    return d.lines()


def transmission_line_sections():
    result = []
    for key, conductors, grounded in (
        ('A', ((124, 'open'), (160, 'open')), False),
        ('B', ((315, 'open'),), True),
        ('C', ((475, '+'), (500, '•')), True),
        ('D', ((647, '+'), (672, '+')), True),
        ('E', ((830, 'coax'),), False),
    ):
        d = Diagram('f ' + key)
        for x, symbol in conductors:
            y = 84
            d.ellipse(x, y, 8.5 if symbol == 'coax' else 4.8,
                      8.5 if symbol == 'coax' else 4.8, 2.1 if symbol == 'coax' else 1.1)
            if symbol == '+':
                d.stroke([(x - 2, y), (x + 2, y)], .9)
                d.stroke([(x, y - 2), (x, y + 2)], .9)
            elif symbol == '•':
                d.ellipse(x, y, 1.1, 1.1)
            elif symbol == 'coax':
                d.ellipse(x, y, 2.7, 2.7, .9)
        if grounded:
            x = conductors[0][0] - (18 if key == 'B' else 4)
            d.stroke([(x, 93), (x + 37, 93)], 1.8)
            for dx in range(0, 37, 12):
                d.stroke([(x + dx, 93), (x + dx - 8, 105)], 1.8)
        result += d.lines()
    return result


def continuous_rate():
    d = Diagram()
    d.stroke([(663, 76), (663, 49), (821, 49), (821, 76)], 1.5)
    d.text(699, 73, 19, 'CONT')
    return d.lines()


def root_bar():
    """The bar the card prints over the z of Math 2's square root, with its short end stroke."""
    d = Diagram('n C')
    d.stroke([(483.2, 79), (512, 79), (512, 84.5)], 1.9)
    return d.lines()


def gaussian_quadrature(upper):
    """The title of MATH 2-19A1, 19A2 and 20A, with the integral sign nearly as high as the card."""
    d = Diagram()
    centers = [(461, 97.4), (463.8, 98.4), (466.6, 96), (469.3, 90.4), (472.8, 79), (476.2, 64), (479.8, 48),
               (483.6, 32), (487.1, 21.8), (490.6, 17.4), (494, 16.7), (496.2, 18.8)]
    widths = [1.6, 1.7, 2, 2.9, 4, 4.6, 4.6, 3.9, 2.8, 1.9, 1.7, 1.6]
    ends = [centers[0], *centers, centers[-1]]
    line = []
    for i, w in enumerate(widths[:-1]):
        a, b, c, e = ends[i:i + 4]
        for t in (0, .25, .5, .75):
            line.append((*(b[k] + t * ((c[k] - a[k]) + t * (2*a[k] - 5*b[k] + 4*c[k] - e[k]
                         + t * (3*(b[k] - c[k]) + e[k] - a[k]))) / 2 for k in (0, 1)), w + t * (widths[i + 1] - w)))
    line.append((*centers[-1], widths[-1]))
    left, right = [], []
    for i, (x, y, w) in enumerate(line):
        a, b = line[max(i - 1, 0)], line[min(i + 1, len(line) - 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        u, v = -dy * w / (2 * math.hypot(dx, dy)), dx * w / (2 * math.hypot(dx, dy))
        left.append((x + u, y + v))
        right.append((x - u, y - v))
    d.polygon(left + right[::-1])
    for x, y in (centers[0], centers[-1]):
        d.ellipse(x, y, 1.9, 1.9)
    d.text(64.5, 72.1, 19.4, 'GAUSSIAN QUADRATURE FOR')
    d.text(473.5, 103.5, 23, 'a')
    if upper == 'b':
        d.text(499.5, 46, 22, 'b')
        d.text(519, 72.1, 23.8, 'f(x)dx')
    else:
        d.text(501, 46.5, 34, upper)
        d.text(528, 72.1, 23.8, 'f(x)dx')
    return d.lines()


def area_shapes():
    result = []
    for key, x in zip('ABCDE', (130, 294, 463, 623, 810)):
        d = Diagram('n ' + key)
        d.text(x - 9, 113, 20, 'S' if key == 'E' else 'A')
        if key == 'A':
            d.ellipse(x + 34, 105, 17, 17, 3.0)
        elif key == 'B':
            d.ellipse(x + 40, 105, 23, 10, 2.9)
        elif key == 'C':
            d.stroke(rectangle(x + 15, 96, 44, 18), 2.8, True)
        elif key == 'D':
            d.stroke([(x + 16, 110), (x + 48, 88), (x + 65, 118)], 2.7, True)
        else:
            d.stroke([(x + 16, 117), (x + 16, 91), (x + 61, 117)], 2.7, True)
        result += d.lines()
    return result


def ee2_interpolation_headings():
    d = Diagram()
    d.text(194, 80, 22, 'LINEAR')
    d.text(454, 80, 22, 'LAGRANGIAN')
    return d.lines()


def bowling():
    result = []
    for x, key in ((329,'B'),(499,'C')):
        d = Diagram('n '+key)
        d.text(x-53, 135, 18, 'ID →')
        d.stroke(rectangle(x, 113, 25, 25), 1.7, True)
        d.stroke([(x,138),(x+25,113)], 1.7)
        if key == 'C':
            d.stroke([(x,113),(x+25,138)], 1.7)
        result += d.lines()
    return result


def horizons():
    result = []
    for x, key, y in ((635,'D',133),(807,'E',129)):
        d = Diagram('n '+key)
        d.ellipse(x,y,9,9,1.5)
        d.ellipse(x,y,.6,.6)
        horizon = y+9 if key == 'D' else y-9
        d.stroke([(x-20,horizon),(x+20,horizon)], 1.35)
        d.text(x+25,136,13,'h_{S} → a')
        result += d.lines()
    return result


def curve_solutions():
    d = Diagram('f E','gold')
    d.text(752,95,13,'→')
    d.text(798,100,13,',')
    d.text(868,100,13,',')
    d.stroke(bezier((771,90),(784,83),(796,89))+[(784,103)], 2, closed=True)
    d.stroke(bezier((812,102),(835,88),(858,102)), 2, closed=True)
    d.stroke([(883,100),(903,83),(923,100)]+bezier((923,100),(902,91),(883,100))[1:-1], 2, closed=True)
    return d.lines()


def predetermined_area():
    d = Diagram('f E','gold')
    d.stroke([(797,84),(797,103),(855,103),(860,81)],1.8)
    d.arrow((797,92),(797,78),1.8,5)
    d.arrow((857,92),(861,77),1.8,5)
    d.arrow((868,90),(881,90),2.6,7)
    for x in range(800,855,8):
        d.stroke([(x,92),(x+4,92)],1.2)
    e = Diagram('n E')
    e.stroke([(796,126),(816,143),(850,125)],1.9)
    e.arrow((844,128),(859,121),1.9,5.5)
    e.arrow((864,133),(876,133),2.6,7)
    for x in range(800,851,8):
        e.stroke([(x,126),(x+4,126)],1.2)
    return d.lines()+e.lines()


def section_output():
    d = Diagram(color='gold')
    d.text(538, 99, 17.7, 'x ↑ y ↑ θ → I_{x′}, I_{y′}, J,I_{xy′}')
    return d.lines()


FIGURES = {
    'CE1-02A2': section_output,
    'ME1-02A2': section_output,
    'CE1-03A': sections,
    'EE1-01A1': network_transfer,
    'EE1-02A': matching,
    'EE1-03A': amplifier_bias_registers,
    'EE1-13A': transmission_line_sections,
    'EE2-04A': ee2_smith_chart_markers,
    'EE2-16A': lambda: matching(hp65=True),
    'EE2-24A': ee2_interpolation_headings,
    'Fin1-15A': continuous_rate,
    'GA1-17A': bowling,
    'Math2-05A': root_bar,
    'Math2-19A1': lambda: gaussian_quadrature('b'),
    'Math2-19A2': lambda: gaussian_quadrature('b'),
    'Math2-20A': lambda: gaussian_quadrature('∞'),
    'NAV-07A': horizons,
    'STD16A': area_shapes,
    'SU1-04A': curve_solutions,
    'SU1-14C': predetermined_area,
}
STRESS = {'SA1-21A1', 'SA1-21A3', 'SA1-21A4'}
NAMES = FIGURES.keys() | BEAMS.keys() | STRESS


def lines(name):
    if name in BEAMS:
        return beam(name)
    if name in STRESS:
        return stress(name)
    return FIGURES[name]()
