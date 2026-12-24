#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The rotate-and-click key press.

    test_key_pivot.py NP_FACE_TEST TREE

A pressed cap pivots on its front edge: its crown and sides move up by the travel and the front's
base stays put, so the front stretches up to the raised crown. The cap's outline (body) and its
front are drawn as one shape from the raised top down to the resting base, so no edge of the moving
cap crosses the front. The front legends stretch downward by half the travel; the crown darkens and
the front brightens. Checked on every default face whose caps press up (TREE is a prepared
build/all-calculators):
  spice    Woodstock, the 19C, Spice, the 65 and 67 (spice_key, travel 3): a body whose lower part
           is the front bevel, a hoop on it;
  classic  the 35 (and its versions), 45, 55, 70 and 80 (classic_key, travel 5): a rim round four
           facets, the front facet lowest;
  tapered  the Voyagers (10C, 11C, 12C, 15C, 16C) and the HP-41s (tapered_cap, travel 3): a body
           that shows as the top, side strips and a 25-unit front band;
  hp10     the HP-10 (travel 5): a beveled body round a flat face.
On the Classic and HP-10 caps, whose fronts are upright, the boundary between the top and the front
moves up by only REVEAL of the travel: the raised top uncovers a copy of its own lower
edge, drawn only while pressed, above the front.

1. In each face file, every pressed state matches its resting state item for item: the body (and
   the front band) written taller by the travel, so the press leaves its base where the cap rests;
   a front path stretched (its top on the moving cap, its base where it rested); the crown parts
   darkened, the front parts brightened (a Voyager or 41 front band by front_amount, so that one
   darker than its top stays darker); the front legends stretched (cap-height box: top fixed, half
   the travel taller); the other legends unchanged. A Classic cap's front facet is stretched from
   REVEAL of the travel above its resting top edge, and the pressed state adds the revealed lower
   edge of its side facets and crown (and of an HP-10 cap's face), each in the darkened top's color,
   from behind the raised top down to the front. A key with no front (the Voyager ON, the
   landscape 41's ON) and the 41's switches press whole, as before.
2. np-face-test render-pressed against render-one, at 1x and 2x, for three keys of each face and
   every key of the 34C, the 45 and the 15C: nothing outside the key's cover changes; the cap's top
   edge moves up by the travel; its bottom strip shows the cap's own front, not the well, which stays
   as it was below the cap; the crown is darker and the front brighter. Across the front, between the
   moved top and the base, no row is drawn in the cap's border color (a solid body's color, which
   contrasts with its front on the Classic, Voyager and 41 caps): the line a moving rim drew across
   the front. On the Classic and HP-10 caps, the boundary between the top and the front,
   down the cap's middle, moves up by REVEAL of the travel. On the 34C's A key the DSP legend's ink keeps its top on the moving cap and
   grows by half the travel.
3. Mutations: the 34C, 45, 15C and 41C pressed whole (no stretch) fail the base-strip check; the
   45 drawn as the first version of the press did (a still copy under a whole moving cap) fails the
   border-row check; the 45 and 35 pressed as before the reveal (the front's top edge moving with
   the whole cap) fail the boundary check.
Every pressed key's front against its top (tests/test_key_fronts.py) runs in the same pass, on the faces named by the fourth
argument (by default the third's).
"""
import math
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

# The press as the default faces draw it.
KEY_BEVEL = (14 / 3, 4, 22 / 3)      # the Classic keys' side, top and bottom bevels
REVEAL = 0.5
CLASSIC_TRAVEL = HP10_TRAVEL = -5
PRESS_TRAVEL = -3
PIVOT_STRETCH = 0.5
PRESSED_CROWN, PRESSED_FRONT = 0.94, 1.11
FRONT_LIMIT = 0.85
HEROS_CAP = 0.729
BASE_HEIGHT, TOP_HEIGHT = 69, 42
LIP = TOP_HEIGHT + 3.8


def tone(line, amount, colors=None):
    """Every color of a face line scaled by `amount` (lighter above 1), each channel capped at white.

    colors: {name: '#rrggbb'}, the face's named colors, toned too (rect and path lines only).
    """
    if colors and line.startswith(('rect ', 'path ')):
        line = ' '.join(colors.get(word, word) for word in line.split(' '))
    return re.sub(r'#[0-9a-fA-F]{6}', lambda m: '#' + ''.join(
        f'{min(255, round(int(m[0][i:i + 2], 16) * amount)):02x}' for i in (1, 3, 5)), line)


def lightness(color):
    """A color's lightness (Rec. 601 luma, 0-255)."""
    r, g, b = (int(color[i:i + 2], 16) for i in (1, 3, 5))
    return 0.299 * r + 0.587 * g + 0.114 * b


def front_amount(front, top, limit=FRONT_LIMIT):
    """How much a pressed flat front of color `front` is brightened beside a top of color `top`.

    PRESSED_FRONT, unless that would bring a front darker than its top at rest above `limit` of the
    darkened top's lightness (or above its own resting share, if that is higher): then the most
    that keeps it there, which may darken it.
    """
    rest = lightness(front) / lightness(top)
    if rest >= 1:
        return PRESSED_FRONT
    ceiling = max(limit, rest) * lightness(tone(top, PRESSED_CROWN))
    if lightness(tone(front, PRESSED_FRONT)) <= ceiling:
        return PRESSED_FRONT
    low, high = 0.0, PRESSED_FRONT
    for _ in range(40):
        middle = (low + high) / 2
        low, high = (middle, high) if lightness(tone(front, middle)) <= ceiling else (low, middle)
    return math.floor(low * 10000) / 10000


# `--every-key` renders every key of the four EVERY faces even with a sample of faces (the release run's).
EVERY_KEY = '--every-key' in sys.argv
sys.argv = [a for a in sys.argv if a != '--every-key']
tool, tree = sys.argv[1], Path(sys.argv[2])
# An optional third argument names the face folders to check (the default run's sample, one per cap kind);
# without it, every one (the release run). The planted mutants run either way.
ONLY = set(sys.argv[3].split(',')) if len(sys.argv) > 3 else None
# An optional fourth names the folders whose pressed fronts are checked (test_key_fronts.py: a pressed key's
# front stays darker than its top); by default the pivot sample's own, so each face is read once.
FRONTS = set(sys.argv[4].split(',')) if len(sys.argv) > 4 else ONLY
SPICE = ('19c', '21', '22', '25', '25c', '27', '29c', '31e', '32e', '33c', '33e', '34c', '37e', '38c', '38e',
         '65', '67')
CLASSICS = ('35-adaptive', '35-v1', '35-v2', '35-v3', '45-adaptive', '55-adaptive', '70-adaptive', '80-adaptive')
TAPERED = tuple(f'{m}-adaptive' for m in ('10c', '11c', '12c', '15c', '16c', '41c', '41cv', '41cx')) + \
    tuple(f'{m}-blanknut' for m in ('41c', '41cv', '41cx'))
FRONT_BAND = 25          # tapered_cap's front band
EVERY = ('34c-adaptive/34c.face', '45-adaptive/45.face', '15c-adaptive/15c.face', '10-adaptive/10.face')
failures = []
border_rows = {}   # family -> keys whose front was scanned for a border-colored row
boundaries = {}    # family -> keys whose top-front boundary was found


def check(ok, message):
    if not ok:
        failures.append(message)
    return ok


def keys_of(lines):
    """code -> (key line fields, resting lines, pressed lines), the state prefixes removed."""
    keys = {}
    for line in lines:
        if line.startswith('key '):
            keys[line.split()[1]] = (line.split(), [], [])
        elif m := re.match(r'when key (-?\d+) ([01]) (.*)', line):
            keys[m[1]][1 + int(m[2])].append(m[3])
    return keys


def cap_top(line):
    fields = line.split(' ', 6)
    scale = re.search(r'\byscale (\S+)', fields[6])
    return float(fields[2]) - HEROS_CAP * float(fields[3]) * (float(scale[1]) if scale else 1) / 2


def travel_of(key):
    """The key's (sideways, vertical) travel: `travel DY` or `travel DX DY`."""
    after = key[key.index('travel') + 1:]
    if len(after) > 1 and re.fullmatch(r'-?[\d.]+', after[1]):
        return float(after[0]), float(after[1])
    return 0.0, float(after[0])


def same(a, b):
    """Two face lines alike, numbers compared to 1e-4 (the generator writes six decimals)."""
    a, b = a.split(), b.split()

    def alike(p, q):
        try:
            return abs(float(p) - float(q)) < 1e-4
        except ValueError:
            return p == q
    return len(a) == len(b) and all(map(alike, a, b))


def taller(rect, grow):
    """A rect line grown downward by `grow` (written independently of the generator's)."""
    fields = rect.split()
    fields[4] = f'{float(fields[4]) + grow:.6f}'
    return ' '.join(fields)


def path_points(line):
    fields = line.split()
    numbers = [float(f) for f in fields[fields.index('M'):] if not f.isalpha()]
    return numbers[0::2], numbers[1::2]


def colors_of(line, named):
    return [named.get(word, word) for word in line.split() if word.startswith('#') or word in named]


def stretched_path(rest, press, grow, named, amount, lowered=0):
    """press is rest's path stretched downward by `grow` (the lowest points `grow` lower, the top
    `lowered` lower; a facet may gain straight sides, so the points need not correspond), its colors
    toned."""
    (rx, ry), (px, py) = path_points(rest), path_points(press)
    return (abs(min(py) - min(ry) - lowered) < 1e-4 and abs(max(py) - max(ry) - grow) < 1e-4 and
            abs(min(px) - min(rx)) < 1e-4 and abs(max(px) - max(rx)) < 1e-4 and
            colors_of(press, {}) == colors_of(tone(rest, amount, named), {}))


def structure(face, family):
    """Check the face's pressed states; return {code: (x, y, w, h, travel, border, front)} for the
    pivoting keys, border the pressed body's solid color (None for a gradient) and front the
    pressed front's color."""
    lines = face.read_text(encoding='utf-8').splitlines()
    named = dict(re.findall(r'(?m)^color (\S+) (#[0-9a-fA-F]{6})$', '\n'.join(lines)))
    caps = {}
    for code, (key, up, down) in keys_of(lines).items():
        where = f'{face.parent.name}/{face.name} key {code}'
        if 'travel' not in key or not up:
            continue
        dx, travel = travel_of(key)
        if dx or travel >= 0:      # the 41's switches slide; nothing here sinks
            check(down == up, f'{where}: a switch changed its press')
            continue
        check(travel == {'classic': CLASSIC_TRAVEL, 'hp10': HP10_TRAVEL}.get(family, PRESS_TRAVEL),
              f'{where}: travel {travel}')
        grow = -travel
        lowered = grow * (1 - REVEAL)
        # The revealed lower edge of the top, drawn only while pressed: after a Classic cap's front
        # facet (its side facets' and its crown's), after an HP-10 cap's body (its face's).
        extra = {'classic': (5, 3), 'hp10': (1, 1)}.get(family)
        if extra:
            at, n = extra
            revealed, down = down[at:at + n], down[:at] + down[at + n:]
        if not check(len(down) == len(up), f'{where}: {len(up)} resting, {len(down)} pressed items'):
            continue
        body = up[0].split()
        if not check(body[0] == 'rect', f'{where}: the cap does not start with its body rect'):
            continue
        x, y, w, h = map(float, body[1:5])
        # The cap's parts in drawing order, the legends after them: a Spice cap's body, five crown
        # paths and the hoop; a Classic cap's rim, rear, left, right and front facets and crown;
        # a tapered cap's body, top highlight, side strips and front band.
        if family == 'tapered':
            n_parts, front = 5, 4
            if not (len(up) > 4 and up[4].startswith('rect ') and abs(float(up[4].split()[4]) - FRONT_BAND) < 1e-4):
                check(down == up, f'{where}: a cap with no front changed its press')   # ON: pressed whole
                continue
            front_top = y + h - FRONT_BAND
        elif family == 'classic':
            n_parts, front, front_top = 6, 4, y + h - KEY_BEVEL[2]
        elif family == 'hp10':
            n_parts, front, front_top = 2, None, y + h - 4
        else:
            n_parts, front, front_top = 7, 6, y + LIP
        # The body: taller by the travel, the front's tone on a Spice or Classic cap (it shows as
        # the front or as the rim), the crown's on a tapered cap (it shows as the top).
        if family == 'hp10':   # its gradient's rear stop darkened as the top, its front stop brightened
            stops = re.search(r'gradient (#\w+) (#\w+)$', up[0])
            body = (taller(up[0], grow)[:-len(stops[0])] +
                    f'gradient {tone(stops[1], PRESSED_CROWN)} {tone(stops[2], PRESSED_FRONT)}')
        else:
            body = tone(taller(up[0], grow), PRESSED_CROWN if family == 'tapered' else PRESSED_FRONT, named)
        check(same(down[0], body), f'{where}: pressed body {down[0]!r}')
        fill = re.search(r'\bfill (\S+)', down[0])
        border = fill[1] if fill else None
        front_color, amount = None, PRESSED_FRONT
        if front is not None:
            rest, press = up[front], down[front]
            if family == 'tapered':   # a flat band: kept darker than the top (the body's fill)
                amount = front_amount(colors_of(rest, named)[0], colors_of(up[0], named)[0])
            ok = (same(press, tone(taller(rest, grow), amount, named)) if rest.startswith('rect ') else
                  rest.startswith('path ') and stretched_path(rest, press, grow, named, amount,
                                                              lowered if family == 'classic' else 0))
            check(ok, f'{where}: the front is not stretched to its resting base: {press!r}')
            front_color = colors_of(press, named)[0]
        if extra:
            # Each revealed part is the darkened color of a top part, and reaches from behind the
            # raised top (above the resting boundary) down to the front's lowered top edge.
            if family == 'classic':
                sources = [up[2], up[3], up[5]]   # the left and right facets, the crown (its lower color)
                facet_top = min(path_points(up[front])[1])
            else:
                sources, facet_top = [up[1]], y + h - 4
            for part, source in zip(revealed, sources):
                color = colors_of(source, named)[-1]
                ys = path_points(part)[1] if part.startswith('path ') else (
                    float(part.split()[2]), float(part.split()[2]) + float(part.split()[4]))
                check(colors_of(part, named) == [tone(color, PRESSED_CROWN)] and min(ys) < facet_top - 0.5
                      and abs(max(ys) - (facet_top + lowered)) < 1.1,
                      f'{where}: revealed part {part!r} (its top {source!r})')
        for rest, press in zip(up[1:n_parts], down[1:n_parts]):
            if front is None or rest is not up[front]:
                check(press == tone(rest, PRESSED_CROWN, named),
                      f'{where}: pressed {rest.split()[0]} is not the crown darkened: {press!r}')
        stretched = []
        for rest, press in zip(up[n_parts:], down[n_parts:]):
            if rest.startswith('text ') and float(rest.split()[2]) > front_top:
                stretched.append((rest, press))
            elif rest.startswith('path ') and min(path_points(rest)[1]) > front_top:
                (_, ry), (_, py) = path_points(rest), path_points(press)
                check(abs(min(py) - min(ry)) < 1e-4 and max(py) > max(ry),
                      f'{where}: front legend path not stretched downward: {press!r}')
                stretched.append((rest, press))
            else:
                check(press == rest, f'{where}: {press!r} differs from {rest!r}')
        texts = [(r, p) for r, p in stretched if r.startswith('text ')]
        if texts and len(texts) == len(stretched):   # a text-only front run: its cap box measured
            bottom = lambda t: 2 * float(t.split()[2]) - cap_top(t)
            top_r, top_p = min(cap_top(r) for r, _ in texts), min(cap_top(p) for _, p in texts)
            grown = max(bottom(p) for _, p in texts) - max(bottom(r) for r, _ in texts)
            check(abs(top_p - top_r) < 0.01 and abs(grown - grow * PIVOT_STRETCH) < 0.01,
                  f'{where}: front legend top {top_p - top_r:+.3f}, grown {grown:.3f}')
        for r, p in texts:
            ys = [float(re.search(r'\byscale (\S+)', t)[1]) if 'yscale' in t else 1 for t in (r, p)]
            check(ys[1] > ys[0], f'{where}: front legend not stretched: {p!r}')
        rgb = lambda c: None if c is None or not c.startswith('#') else np.array(
            [int(c[i:i + 2], 16) for i in (1, 3, 5)], float)
        caps[int(code)] = (x, y, w, h, travel, rgb(border), rgb(front_color), front_top, amount)
    return caps


def render(kml, size, code=None):
    with tempfile.TemporaryDirectory() as scratch:
        out = Path(scratch) / 'o.bgra'
        command = ([tool, 'render-pressed', str(kml), *map(str, size), str(code), str(out)] if code is not None
                   else [tool, 'render-one', str(kml), *map(str, size), str(out)])
        subprocess.run(command, check=True, capture_output=True)
        return np.frombuffer(out.read_bytes(), np.uint8).reshape(size[1], size[0], 4)[..., 2::-1].astype(float)


def luma(a):
    return a @ [0.299, 0.587, 0.114]


def pixels(face, kml, caps, codes, s, family):
    lines = face.read_text(encoding='utf-8').splitlines()
    fw, fh = map(float, next(l.split()[1:3] for l in lines if l.startswith('size ')))
    keys = keys_of(lines)
    size = (round(fw * s), round(fh * s))
    rest_rgb = render(kml, size)
    rest = luma(rest_rgb)
    P = lambda v: int(round(v * s))
    for code in codes:
        where = f'{face.parent.name}/{face.name} key {code} at {s:g}x'
        x, y, w, h, travel, border, front_rgb, front_top, amount = caps[code]
        lift = -travel * s
        key = keys[str(code)][0]
        cx, cy, cw, ch = map(float, key[key.index('cover') + 1:key.index('cover') + 5])
        down_rgb = render(kml, size, code)
        down = luma(down_rgb)
        outside = np.ones_like(rest, bool)
        outside[max(P(cy) - 1, 0):P(cy + ch) + 1, max(P(cx) - 1, 0):P(cx + cw) + 1] = False
        check(np.array_equal(rest[outside], down[outside]), f'{where}: pixels outside the cover changed')
        cols = slice(P(x + 9), P(x + w - 9))
        base = slice(P(y + h - 2.4), P(y + h - 0.6))
        below = slice(P(y + h + 0.6), P(y + h + 1.8))
        base_rest, base_down = np.median(rest[base, cols]), np.median(down[base, cols])
        well = np.median(rest[below, cols])
        # The strip the press uncovers is the cap's own front (brightened), not the well.
        check(abs(base_down - base_rest * amount) <= 3 + 0.04 * base_rest,
              f'{where}: the base strip shows {base_down:.0f}, the resting front {base_rest:.0f}')
        check(np.allclose(down[below, cols], rest[below, cols], atol=1), f'{where}: the well under the cap moved')
        light = abs(base_rest - well) >= 15     # a cap the well can be told from
        if light:
            above = slice(P(y - 2.4), P(y - 0.6))
            check(np.median(down[above, cols]) > np.median(rest[above, cols]) + 15,
                  f'{where}: the cap top did not move up into the well')
        if family == 'classic':
            side, rear, front = KEY_BEVEL
            top, bottom, left, right = y + rear + 3, y + h - front - 3, x + side + 3, x + w - side - 3
        elif family == 'tapered':
            top, bottom, left, right = y + 9, front_top - 3, x + 6, x + w - 6
        elif family == 'hp10':
            top, bottom, left, right = y + 7, y + h - 7, x + 7, x + w - 7
        else:
            top, bottom, left, right = y + 10, y + TOP_HEIGHT - 8, x + 12, x + w - 12
        crown_rest = rest[P(top):P(bottom), P(left):P(right)]
        crown_down = down[P(top) - round(lift):P(bottom) - round(lift), P(left):P(right)]
        ratio = np.median(crown_down) / np.median(crown_rest)
        check(0.88 < ratio < 0.99, f'{where}: crown {ratio:.3f} of its resting lightness')
        # The front beside its legends, above the uncovered strip.
        if family == 'tapered':
            rows_rest = rows_down = slice(P(y + h - 20), P(y + h - 6))
            zones = ((x + 3.5, x + 7.5), (x + w - 7.5, x + w - 3.5))
        elif family == 'hp10':
            rows_rest = rows_down = slice(P(y + h - 3.5), P(y + h - 1.5))
            zones = ((x + 8, x + w - 8),)
        elif family == 'classic':   # the facet's top edge moves up by REVEAL of the travel
            rows_rest = slice(P(y + h - 6), P(y + h - 4))
            rows_down = slice(P(y + h - 6) - round(lift * REVEAL), P(y + h - 4) - round(lift * REVEAL))
            zones = ((x + 7.5, x + 10), (x + w - 10, x + w - 7.5))
        else:
            rows_rest = slice(P(y + h - 6), P(y + h - 4))
            rows_down = slice(P(y + h - 6) - round(lift), P(y + h - 4) - round(lift))
            zones = ((x + 7.5, x + 10), (x + w - 10, x + w - 7.5))
        sides = np.concatenate([down[rows_down, P(a):P(b)].ravel() for a, b in zones])
        sides_rest = np.concatenate([rest[rows_rest, P(a):P(b)].ravel() for a, b in zones])
        if np.median(sides_rest) >= 25:
            ratio = np.median(sides) / np.median(sides_rest)
            check(abs(ratio - amount) < 0.07, f'{where}: front {ratio:.3f} of its resting lightness, not {amount:.3f}')
        # No row across the front in the border's color, from the moved top to the base.
        if border is not None and front_rgb is not None:
            contrast = np.abs(border - front_rgb).max()
            if contrast >= 9:
                border_rows[family] = border_rows.get(family, 0) + 1
                start = P(front_top) - round(lift * (REVEAL if family == 'classic' else 1)) + 2
                band = down_rgb[start:P(y + h - 1.5), P(x + 10):P(x + w - 10)]
                near = (np.abs(band - border).max(axis=2) <= contrast / 3).mean(axis=1)
                row = int(np.argmax(near)) if len(near) else 0
                check(not len(near) or near[row] < 0.5,
                      f'{where}: a row across the front ({row + start}) is {near[row]:.0%} the border color')
        if family in ('classic', 'hp10'):
            # The boundary between the top and the front, down the cap's middle (where the rows
            # cross halfway from the top's lower edge to the front), moves up by REVEAL of the travel.
            middle = slice(P(x + w / 2 - 4), P(x + w / 2 + 4))
            low = y + h - (1.5 if family == 'hp10' else 3)

            def boundary(a, raised):
                """The row of the sharpest step (over one unit) from the top's lower edge, below
                its legends, down to the front, and the step's size."""
                start = P(front_top - 4 - raised)
                rows = np.median(a[start:P(low), middle], axis=1)
                steps = np.abs(rows[P(1):] - rows[:-P(1)])
                at = int(np.argmax(steps))
                return start + at + P(1) / 2, steps[at]
            (at_rest, edge_rest), (pressed, edge_down) = boundary(rest, 0), boundary(down, lift / s)
            # A cap whose top darkens into its front's color (the 35's blue keys) has no edge to find.
            if min(edge_rest, edge_down) >= 6:
                boundaries[family] = boundaries.get(family, 0) + 1
                moved = at_rest - pressed
                check(abs(moved - lift * REVEAL) <= 1.01 * max(1, s / 2),
                      f'{where}: the boundary between the top and the front moved {moved}px, not '
                      f'{lift * REVEAL:g}px (REVEAL of the travel)')
        if face.parent.name == '34c-adaptive' and code == 11 and face.name == '34c.face':
            band = slice(P(x + 20), P(x + w - 20))

            def ink(a, top, bottom):
                rows = np.nonzero((a[P(top):P(bottom), band] < 60).sum(1) > 2)[0]
                return P(top) + rows[0], P(top) + rows[-1]
            r0, r1 = ink(rest, y + LIP + 2, y + h)
            d0, d1 = ink(down, y + LIP - 1, y + h)
            check(abs((r0 - d0) - lift) <= 1.01, f'{where}: legend top moved {r0 - d0}px, the cap {lift:g}px')
            grown = (d1 - d0) - (r1 - r0)
            check(abs(grown - lift * PIVOT_STRETCH) <= 1.01, f'{where}: legend grew {grown}px, '
                  f'not half the travel ({lift * PIVOT_STRETCH:g}px)')


folders = {tree / f'{m}-{kind}': 'spice' for m in SPICE for kind in ('adaptive', 'old')
           if (tree / f'{m}-{kind}').is_dir()}
folders.update({tree / name: 'classic' for name in CLASSICS})
folders.update({tree / name: 'tapered' for name in TAPERED})
folders[tree / '10-adaptive'] = 'hp10'
missing = [p.name for p, family in folders.items() if family != 'spice' and not p.is_dir()]
check(ONLY is not None or (sum(f == 'spice' for f in folders.values()) >= 17 and not missing),
      f'{len(folders)} face folders; missing {missing}')
if ONLY is not None:
    folders = {p: family for p, family in folders.items() if p.name in ONLY}
    check(len(folders) == len(ONLY), f'sample {sorted(ONLY)}: found {sorted(p.name for p in folders)}')
faces = 0
for folder, family in sorted(folders.items()):
    if not folder.is_dir():
        continue
    for face in sorted(folder.glob('*.face')):
        kml = folder / f'{face.stem}.kml'
        kml = kml if kml.exists() else next(folder.glob('*.kml'))
        caps = structure(face, family)
        faces += 1
        if not check(len(caps) >= 20, f'{folder.name}/{face.name}: {len(caps)} pivoting keys'):
            continue
        codes = sorted(caps)
        every = f'{folder.name}/{face.name}' in EVERY
        # Every key of the EVERY faces at release; every fourth of them in the default run's sample.
        sample = (codes if ONLY is None or EVERY_KEY else codes[::4]) if every else [codes[0], codes[len(codes) // 2], codes[-1]]
        for s in (1, 2):
            pixels(face, kml, caps, sample, s, family)


def mutant(folder, stem, family, sample, rewrite, catch, label):
    """Render the face with each sampled key's pressed state rewritten; the pixel checks must fail
    with `catch` on every key, at 2x."""
    source = tree / folder
    if not source.is_dir():
        return
    caps = structure(source / f'{stem}.face', family)
    with tempfile.TemporaryDirectory() as scratch:
        copy = Path(scratch) / folder
        shutil.copytree(source, copy)
        face = copy / f'{stem}.face'
        lines = face.read_text(encoding='utf-8').splitlines()
        named = dict(re.findall(r'(?m)^color (\S+) (#[0-9a-fA-F]{6})$', '\n'.join(lines)))
        keys = keys_of(lines)
        out, done = [], set()
        for line in lines:
            m = re.match(r'when key (\d+) ([01]) ', line)
            if m and int(m[1]) in sample and m[2] == '1':
                if m[1] not in done:
                    done.add(m[1])
                    _, up, down = keys[m[1]]
                    out += [f'when key {m[1]} 1 {item}' for item in rewrite(up, caps[int(m[1])], named, down)]
                continue
            out.append(line)
        face.write_text('\n'.join(out) + '\n', encoding='utf-8')
        kept = len(failures)
        pixels(face, copy / f'{stem}.kml', caps, sample, 2, family)
        caught = [f for f in failures[kept:] if catch in f]
        del failures[kept:]
        check(len(caught) == len(sample), f'{stem} mutation ({label}) caught on {len(caught)} of {len(sample)} keys')
        print(f'mutation caught: {stem.upper()} {label}: {len(caught)} of {len(sample)} keys')


def whole(up, cap, named, down=None):
    """The cap pressed whole, shaded but not stretched: its base lifts off the well."""
    return [tone(line, PRESSED_FRONT if i == 0 else 1, named) if line.startswith(('rect ', 'path ')) else line
            for i, line in enumerate(up)]


def still_copy(up, cap, named, down=None):
    """The press as first drawn on the Classics: a still copy (the rim and front facet, lowered by
    the travel) under the whole cap moved up, whose rim's lower edge crosses the front."""
    grow = -cap[4]
    paths = [l for l in up if l.startswith('path ')]
    facet = max(paths, key=lambda l: max(path_points(l)[1]))

    def lowered(line):
        fields = line.split()
        if fields[0] == 'rect':
            fields[2] = f'{float(fields[2]) + grow:.6f}'
            return ' '.join(fields)
        start = fields.index('M')
        axis = 0
        for i in range(start, len(fields)):
            if not fields[i].isalpha():
                fields[i] = f'{float(fields[i]) + grow * axis:.6f}'
                axis = 1 - axis
        return ' '.join(fields)
    return [tone(lowered(up[0]), PRESSED_FRONT), tone(lowered(facet), PRESSED_FRONT), *whole(up, cap, named)]


def unrevealed(up, cap, named, down):
    """The press before the reveal: the face's pressed state without its revealed parts, a Classic
    front facet's top edge raised back to move with the whole cap."""
    x, y, w, h, travel = cap[:5]
    lowered = -travel * (1 - REVEAL)
    if len(down) > len(up) + 1:   # a Classic cap: rim, rear, left, right, front, three revealed, crown
        fields = down[4].split()
        start, axis = fields.index('M'), 0
        for i in range(start, len(fields)):
            if not fields[i].isalpha():
                if axis and float(fields[i]) < y + h - 8 + lowered + 0.1:   # the facet's top edge
                    fields[i] = f'{float(fields[i]) - lowered:.6f}'
                axis = 1 - axis
        return [*down[:4], ' '.join(fields), *down[8:]]
    return [down[0], *down[2:]]   # an HP-10 cap: body, the revealed face edge, face


for folder, stem, family, sample in (('34c-adaptive', '34c', 'spice', [11, 25]),
                                     ('45-adaptive', '45', 'classic', [64, 72]),
                                     ('15c-adaptive', '15c', 'tapered', [42, 43]),
                                     ('41c-adaptive', '41c', 'tapered', [31])):
    mutant(folder, stem, family, sample, whole, 'base strip', 'pressed whole: its uncovered strips show the well')
mutant('45-adaptive', '45', 'classic', [64, 84], still_copy, 'border color',
       'a still copy under the moving cap: its rim crosses the front')
for folder, stem, family, sample in (('45-adaptive', '45', 'classic', [31, 64]), ('35-adaptive', '35', 'classic', [52, 73]),
                                     ('10-adaptive', '10', 'hp10', [21, 31])):
    mutant(folder, stem, family, sample, unrevealed, 'boundary', 'the front moving with the whole cap')
import test_key_fronts  # noqa: E402  (the same faces, the same renders' tool)
failures += test_key_fronts.run(tool, tree, FRONTS)
print('border-row check ran on ' + ', '.join(f'{n} {family}' for family, n in sorted(border_rows.items())) +
      ' key renders')
least = {family: 5 for family in set(folders.values())} if ONLY is not None else {'classic': 50, 'tapered': 50}
check(all(border_rows.get(family, 0) >= n for family, n in least.items() if family in ('classic', 'tapered')),
      f'the border-row check ran on too few keys: {border_rows}')
print('boundary check ran on ' + ', '.join(f'{n} {family}' for family, n in sorted(boundaries.items())) +
      ' key renders')
least = {family: 5 for family in set(folders.values())} if ONLY is not None else {'classic': 80, 'hp10': 40}
check(all(boundaries.get(family, 0) >= n for family, n in least.items() if family in ('classic', 'hp10')),
      f'the boundary check ran on too few keys: {boundaries}')
for failure in failures:
    print('FAIL', failure)
print(f'{"FAIL" if failures else "PASS"} the pivoting press on {faces} faces in '
      f'{sum(p.is_dir() for p in folders)} folders'
      + (f': {len(failures)} failures' if failures else ''))
sys.exit(1 if failures else 0)
