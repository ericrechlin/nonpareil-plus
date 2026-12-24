#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write the HP-75C keyboard overlays that are drawn from a source file.

    python3 tools/make_hp75_overlays.py            # write nui/overlays/75/*.nov
    python3 tools/make_hp75_overlays.py --check    # fail if a .nov file differs from its source

tools/overlay_sources_hp75/*.json hold, for each overlay, either

  * a card read from a scan ("holes" and "labels"): the 64 key cutouts of the card and every
    printed word, symbol and drawing, measured on the scan in its pixels (the scan itself is
    named by its SHA-256 and is not needed here); or
  * a card designed from a table ("legends"): which key gets which legend, in key units.

The card's cutouts are the HP-75's 64 keys in the face's rows (tools/hp75_face_geometry.py), so a
position on the card becomes a position relative to the key it is nearest to: DX and DY in
key widths and heights, as the .nov format has it. Sizes are scaled by the key's height.
The Text Formatter overlay (nui/overlays/75/text-formatter.nov) predates this tool and is
not written by it.
"""
import argparse
import json
import statistics
import sys
from pathlib import Path

from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import hp75_face_geometry as G   # noqa: E402

SRC = ROOT / 'tools/overlay_sources_hp75'
OUT = ROOT / 'nui/overlays/75'
FONTS = ROOT / 'pacs/adaptive/faces/75c-adaptive'
CAP = 0.729                     # the keyboard font's capitals, in ems (doc/native/overlay-format.md)
STROKE = 2.6                    # a printed line, in face design pixels

KEY_ROWS = [[t[0] for t in row] for row in G._LAYOUT]
KEY_ORDER = [name for row in KEY_ROWS for name in row]
KEY_ROWS_OF = {name: i for i, row in enumerate(KEY_ROWS) for name in row}
BOX = {key.name: key.box for key in G.KEYS}
# A legend's DX and DY are in units of the key's cap top, which the face draws inside the dark box: 4
# pixels in from its left, top and right and 6 from its bottom (the face's key rectangle). A card's
# cutout is mapped onto that rectangle, so a point at a fraction of a cutout is at the same fraction of the cap.
RECT = {name: (x + 4, y + 4, w - 8, h - 10) for name, (x, y, w, h) in BOX.items()}


def units(name, x, y):
    """DX and DY of a design point, in the units of the key's cap top."""
    rx, ry, rw, rh = RECT[name]
    return (x - rx) / rw, (y - ry) / rh


def design(name, fx, fy):
    """The design point at a fraction of a key's cap top."""
    rx, ry, rw, rh = RECT[name]
    return rx + fx * rw, ry + fy * rh


def at_key(name, fx, fy):
    """A point at a fraction of a key's cutout, as DX and DY (the same fractions of the cap top)."""
    return fx, fy


def code(name):
    return G.CODES[name]


INV = {code(name): name for name in KEY_ORDER}


def num(v):
    s = f'{v:.4f}'.rstrip('0').rstrip('.')
    return '0' if s in ('-0', '') else s


def width_of(text, size, weight):
    """The natural width of a string in the keyboard font, in design pixels (no kerning)."""
    font = TTFont(FONTS / {'bold': 'NonpareilHeros-Bold-75c.ttf', 'medium': 'NonpareilHeros-Medium-75c.ttf',
                           '': 'NonpareilHeros-75c.ttf'}[weight])
    cmap, hmtx, upm = font.getBestCmap(), font['hmtx'], font['head'].unitsPerEm
    return sum(hmtx[cmap[ord(c)]][0] for c in text) * size / upm


def ink_center(char, weight):
    """Where the ink of a glyph is centered, in em above the middle of the capitals, in the keyboard font."""
    font = TTFont(FONTS / {'bold': 'NonpareilHeros-Bold-75c.ttf', 'medium': 'NonpareilHeros-Medium-75c.ttf',
                           '': 'NonpareilHeros-75c.ttf'}[weight])
    glyphs, upm = font['glyf'], font['head'].unitsPerEm
    cmap = font.getBestCmap()
    box = glyphs[cmap[ord(char)]]
    cap = glyphs[cmap[ord('H')]]
    return ((box.yMin + box.yMax) / 2 - (cap.yMin + cap.yMax) / 2) / upm


class Card:
    """The cutouts of a scanned card, and the way from its pixels to the face's keys."""

    def __init__(self, src):
        self.holes = [tuple(h) for h in src['holes']]
        if len(self.holes) != len(KEY_ORDER):
            raise SystemExit(f'{src["name"]}: {len(self.holes)} cutouts, the keyboard has {len(KEY_ORDER)}')
        self.keys = list(zip(KEY_ORDER, self.holes))
        self.row_rule = src.get('row_rule', False)

    def row_of(self, y):
        """The row whose keys a legend at this height belongs to: the first row whose cutouts the legend
        is above, or no lower than half way down. A legend between two rows belongs to the lower one."""
        tops = {}
        for name, (hx, hy, hw, hh) in self.keys:
            tops.setdefault(KEY_ROWS_OF[name], (hy, hh))
        for row, (hy, hh) in sorted(tops.items()):
            if y < hy + 0.5 * hh:
                return row
        return max(tops)

    def nearest(self, x, y):
        """The key whose cutout is nearest to a point, with the point in that key's units.
        With a row rule, among the keys of the row the point's height belongs to."""
        row = self.row_of(y) if self.row_rule else None

        def distance(item):
            name, (hx, hy, hw, hh) = item
            if row is not None and KEY_ROWS_OF[name] != row:
                return float('inf')
            return ((x - (hx + hw / 2)) / hw) ** 2 + ((y - (hy + hh / 2)) / hh) ** 2
        name, (hx, hy, hw, hh) = min(self.keys, key=distance)
        return (name, *at_key(name, (x - hx) / hw, (y - hy) / hh))

    def height_scale(self, name):
        """Design pixels per scan pixel, down the key."""
        _, (_, _, _, hh) = next(k for k in self.keys if k[0] == name)
        return BOX[name][3] / hh

    def gutter(self, x, y, pull=1.0):
        """A point between two keys of a row, as the same fraction of the gap on the face.

        The card's cutouts stand further apart, for their width, than the face's keys, so a legend
        printed in a gap is placed by where it is in the gap. Returns the left key and DX, DY in
        that key's units, or None when the point is not in a gap."""
        for i, (name, (hx, hy, hw, hh)) in enumerate(self.keys[:-1]):
            nxt_name, (nx, ny, nw, nh) = self.keys[i + 1]
            if abs(ny - hy) > hh / 2 or not hx + hw <= x <= nx or not hy - 0.9 * hh <= y <= hy + 1.2 * hh:
                continue
            fx, fy, fw, fh = BOX[name]
            gx, gy, gw, gh = BOX[nxt_name]
            t = (x - (hx + hw)) / (nx - (hx + hw))
            t = 0.5 + (t - 0.5) * pull           # a pull below 1 moves the point toward the middle
            return (name, *at_key(name, 1 + t * (gx - (fx + fw)) / fw, (y - hy) / hh))
        return None

def place(card, x, y, in_gap=False):
    """Where a card point goes on the face: the key it is tied to, and DX, DY. A drawing or a
    letter of a word printed up a gap between keys keeps its place in the gap (in_gap)."""
    return (in_gap and card.gutter(x, y)) or card.nearest(x, y)


def point(card, x, y, in_gap=True, anchor=None, pull=1.0):
    """A card point as `KEY DX DY`. With an anchor key, every point of a drawing is given relative
    to the same key, so the rows' stagger cannot bend a line that crosses rows."""
    if anchor:
        gap = card.gutter(x, y, pull) if in_gap else None
        if gap and gap[0] == anchor:
            name, dx, dy = gap
        else:
            name = anchor
            hx, hy, hw, hh = card.holes[KEY_ORDER.index(anchor)]
            dx, dy = at_key(name, (x - hx) / hw, (y - hy) / hh)
        return f'{code(name)} {num(dx)} {num(dy)}'
    name, dx, dy = place(card, x, y, in_gap)
    return f'{code(name)} {num(dx)} {num(dy)}'


def scan_overlay(src):
    card = Card(src)
    colors = src['colors']
    weight = src.get('weight', 'bold')
    lines = [f'# {src["name"]} keyboard card for the HP-75.',
             'overlay 1', f'name "{src["name"]}"', 'family hp75', f'source "{src["source"]}"',
             f'color shift {colors["shift"]}', f'color control {colors["control"]}',
             f'color plain {colors["plain"]}', f'plate {colors["plate"]} edge {colors["plate"]}', '']
    labels = src['labels']
    # The cap height of a class of legends on this card, as the median of its words of capitals.
    caps = {}
    for label in labels:
        text = label['text']
        if label['kind'] == 'word' and len(text) >= 3 and text.isalpha() and text.isupper():
            x0, y0, x1, y1 = label['box']
            caps.setdefault(label['ink'], []).append(y1 - y0 + 1)
    cap = {ink: statistics.median(v) for ink, v in caps.items()}
    stack_cap = statistics.median([label['cap'] for label in labels if label['kind'] == 'stack'] or [cap['plain']])
    # A line of shifted symbols stands where the symbols that are symmetrical about the middle of
    # the capitals stand; the others (the quote, the apostrophe, the caret) are set on the same line.
    centers = sorted((label['box'][1] + label['box'][3]) / 2 for label in labels
                     if label['kind'] == 'word' and label['text'] in set('#$%&@()[]'))
    lines_at = []
    for y in centers:
        if lines_at and y - lines_at[-1][-1] < 20:
            lines_at[-1].append(y)
        else:
            lines_at.append([y])
    lines_at = [statistics.median(v) for v in lines_at]
    # The line of a row of words of capitals: where their middles stand, to put the symbols on it too.
    word_mid = sorted((label['box'][1] + label['box'][3]) / 2 for label in labels
                      if label['kind'] == 'word' and len(label['text']) >= 3 and label['text'].isalpha()
                      and label['text'].isupper())
    word_lines = []
    for y in word_mid:
        if word_lines and y - word_lines[-1][-1] < 20:
            word_lines[-1].append(y)
        else:
            word_lines.append([y])
    word_lines = [statistics.median(v) for v in word_lines]
    clearance = 4.0             # design pixels more between a legend and the key below it
    tall = set('!#$%&()[]@^<>?:')       # the symbols set with their ink centered on the line
    row_rule = card.row_rule
    hole_h = statistics.median(h[3] for h in card.holes)

    def face_y(name, y):
        """The design y of a card y, by the key the card y is measured from."""
        hx, hy, hw, hh = card.holes[KEY_ORDER.index(name)]
        return design(name, 0, (y - hy) / hh)[1]

    # The legends over the top row must stay on the plate: their capitals no higher than top_clear (design y).
    lift = 0.0
    top_clear = src.get('top_clear')
    row0_top = min(h[1] for h in card.holes[:12])
    if top_clear is not None:
        capmid = []
        for label in labels:
            if label['kind'] == 'word' and label['box'][3] < row0_top + 3 and len(label['text']) >= 3:
                bx0, by0, bx1, by1 = label['box']
                nm, _, _ = card.nearest((bx0 + bx1) / 2, (by0 + by1) / 2)
                size_ = cap.get(label['ink'], by1 - by0 + 1) * card.height_scale(nm) / CAP
                capmid.append(face_y(nm, (by0 + by1) / 2) - clearance - size_ * CAP / 2)
        if capmid:
            lift = max(0.0, top_clear - min(capmid))            # design pixels down

    def hscale(name):
        """Design pixels per scan pixel along the row: the keys' pitch against the cutouts'."""
        i = KEY_ORDER.index(name)
        j = i + 1 if i + 1 < len(KEY_ORDER) and KEY_ROWS_OF[KEY_ORDER[i + 1]] == KEY_ROWS_OF[name] else i - 1
        a, b = card.holes[i], card.holes[j]
        return abs(BOX[KEY_ORDER[j]][0] - BOX[name][0]) / abs(b[0] - a[0])

    out = []
    for label in labels:
        kind, text, ink = label['kind'], label['text'], label['ink']
        x0, y0, x1, y1 = label['box']
        if lift and kind in ('word', 'bracket') and y1 < row0_top + 3:
            shift = lift / card.height_scale(card.nearest((x0 + x1) / 2, (y0 + y1) / 2)[0])
            y0, y1 = y0 + shift, y1 + shift
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        name, dx, dy = place(card, cx, cy)
        scale = card.height_scale(name)
        if label.get('anchor'):                              # a drawing past the keys' ends: one key for all
            name = label['anchor']
            hx, hy, hw, hh = card.holes[KEY_ORDER.index(name)]
            dx, dy = at_key(name, (cx - hx) / hw, (cy - hy) / hh)
            scale = card.height_scale(name)
        if kind == 'word':
            if text == '"' and row_rule and word_lines:
                # Two vertical bars of one length, centered on the row's line of capitals.
                line = min(word_lines, key=lambda y: abs(y - cy))
                for qx in (x0 + 1.5, x1 - 1.5):
                    nm, bdx, _ = card.nearest(qx, line)
                    mid, half = face_y(nm, line), src.get('quote_bar', 19) / 2
                    out.append(f'line {code(nm)} {num(bdx)} {num(units(nm, 0, mid - half)[1])} '
                               f'{code(nm)} {num(bdx)} {num(units(nm, 0, mid + half)[1])} {num(2.2)} {ink}')
                continue
            if text == '"':                                 # the font has no quote: two strokes
                for qx in (x0 + 1.5, x1 - 1.5):
                    out.append(f'line {point(card, qx, y0, False)} {point(card, qx, y1, False)} {num(2.2)} {ink}')
                continue
            if text == '/':                                 # a tall slash between a word and its stack
                out.append(f'line {point(card, x0, y1)} {point(card, x1, y0)} {num(STROKE)} {ink}')
                continue
            own = y1 - y0 + 1
            px = own if own > 1.4 * cap.get(ink, own) else cap.get(ink) or cap.get('plain') or 15
            size = round(px * scale / CAP, 1)
            near = min(lines_at, key=lambda y: abs(y - cy)) if lines_at else None
            symbol = len(text) == 1 and not text.isalnum()
            if row_rule and symbol and word_lines:
                # On its row's line of capitals: a symbol of the tall set with its ink centered on it, the
                # apostrophe where the font puts it; the colon centered over its key.
                line = min(word_lines, key=lambda y: abs(y - cy))
                name, dx, _ = card.nearest(cx, line)
                scale = card.height_scale(name)
                size = round((cap.get(ink) or cap.get('plain', 15)) * scale / CAP, 1)
                if text == ':':
                    dx, line = 0.5, line - 1.5
                anchor = face_y(name, line) + (ink_center(text, weight) * size if text in tall else 0)
                dy = units(name, 0, anchor)[1]
            else:
                if symbol and near is not None and abs(near - cy) < 14:
                    name, dx, dy = card.nearest(cx, near)
                    scale = card.height_scale(name)
                if y1 < card.holes[KEY_ORDER.index(name)][1]:       # above its key: keep clear of the cap
                    dy -= clearance / BOX[name][3]
            natural = width_of(text, size, weight)
            measured = (x1 - x0 + 1) * hscale(name)
            xscale = ''
            if len(text) >= 3 and natural and abs(measured / natural - 1) > 0.04:
                xscale = f' xscale {num(max(0.5, min(1.5, measured / natural)))}'
            out.append(f'text {code(name)} {num(dx)} {num(dy)} {num(size)} {ink} center {weight}{xscale} "{text}"')
        elif kind == 'stack':
            capm = stack_cap
            size = round(capm * scale / CAP, 1)
            n = len(text)
            top, bottom = y0 + capm / 2, y1 - capm / 2
            spots = [point(card, cx, top + (bottom - top) * i / (n - 1), True, name, 0.3) for i in range(n)]
            if n > 1 and row_rule:
                # The face's rows stand closer than the card's: no letter may be taller than 0.85 of the
                # distance between two, as measured on the face, or the letters run together.
                ys = []
                for spot in spots:
                    key, _, ky = spot.split()
                    ys.append(RECT[INV[int(key)]][1] + float(ky) * RECT[INV[int(key)]][3])
                pitch = min(b - a for a, b in zip(ys, ys[1:]))
                size = min(size, round(0.85 * pitch / CAP, 1))
            for spot, ch in zip(spots, text):
                out.append(f'text {spot} {num(size)} {ink} center {weight} "{ch}"')
        elif kind == 'bracket':                             # the bracket joining a legend to its word
            t = num(STROKE)
            out.append(f'line {point(card, x0, y0 + 1, True, name)} {point(card, x1, y0 + 1, True, name)} {t} {ink}')
            out.append(f'line {point(card, x1 - 1, y0, True, name)} {point(card, x1 - 1, y1, True, name)} {t} {ink}')
        elif kind in ('arrow-left', 'arrow-down'):
            t = num(STROKE)
            h = (y1 - y0) if kind == 'arrow-left' else (x1 - x0)
            head = min(h * 0.55, 9)
            if kind == 'arrow-left':
                my = (y0 + y1) / 2
                tip, tail = (x0 + 1, my), (x1, my)
                out.append(f'line {point(card, *tail, True, name)} {point(card, *tip, True, name)} {t} {ink}')
                out.append(f'line {point(card, *tip, True, name)} {point(card, tip[0] + head, my - head * 0.7, True, name)} {t} {ink}')
                out.append(f'line {point(card, *tip, True, name)} {point(card, tip[0] + head, my + head * 0.7, True, name)} {t} {ink}')
            else:
                mx = (x0 + x1) / 2
                tip, tail = (mx, y1 - 1), (mx, y0)
                out.append(f'line {point(card, *tail, True, name)} {point(card, *tip, True, name)} {t} {ink}')
                out.append(f'line {point(card, *tip, True, name)} {point(card, mx - head * 0.7, tip[1] - head, True, name)} {t} {ink}')
                out.append(f'line {point(card, *tip, True, name)} {point(card, mx + head * 0.7, tip[1] - head, True, name)} {t} {ink}')
        else:
            raise SystemExit(f'{src["name"]}: unknown label kind {kind}')
    lines.extend(out)
    logo = src.get('logo')
    if logo:
        lines.extend(['', f'# {logo["name"]}, traced from the scan (tools/trace_logo.py)'])
        lines.extend(logo_path(card, logo))
    word = src.get('lettering')
    if word:
        # A wordmark set in the keyboard font, in design pixels: its left edge, the middle of its capitals
        # and the width it spans, as the traced mark it replaces stood.
        name = word['key']
        bx, by, bw, bh = RECT[name]
        natural = width_of(word['text'], word['size'], word.get('weight', ''))
        xscale = f' xscale {num(word["width"] / natural)}' if abs(word['width'] / natural - 1) > 0.02 else ''
        lines.extend(['', f'# {word["name"]}, set in the keyboard font',
                      f'text {code(name)} {num((word["left"] - bx) / bw)} {num((word["middle"] - by) / bh)} '
                      f'{num(word["size"])} {word["ink"]} left {word.get("weight", "")}{xscale} "{word["text"]}"'])
        mark = word.get('mark')
        if mark:                                            # the small raised registered sign, centered on a point
            weight_ = word.get('weight', '')
            anchor = mark['y'] + ink_center(mark['text'], weight_) * mark['size']
            lines.append(f'text {code(name)} {num((mark["x"] - bx) / bw)} {num((anchor - by) / bh)} '
                         f'{num(mark["size"])} {word["ink"]} center {weight_} "{mark["text"]}"')
    return '\n'.join(lines) + '\n'


def logo_path(card, logo):
    """The wordmark's outlines as one filled path: cubic curves, in key units."""
    left, top, height = logo['left_px'], logo['top_px'], logo['height_px']

    def p(x, y):
        return point(card, left + x * height, top + y * height)

    commands = []
    for contour in logo['contours']:
        sx, sy = contour['start']
        commands.append(f'M {p(sx, sy)}')
        for seg in contour['segments']:
            if len(seg) == 2:
                commands.append(f'L {p(*seg)}')
            else:
                c1x, c1y, c2x, c2y, x, y = seg
                commands.append(f'C {p(c1x, c1y)} {p(c2x, c2y)} {p(x, y)}')
        commands.append('Z')
    # At most 64 tokens to a line; every command here breaks at a command boundary.
    rows, row, tokens = [], [], 0
    for command in commands:
        n = len(command.split())
        if tokens + n > 60:
            rows.append(row)
            row, tokens = [], 0
        row.append(command)
        tokens += n
    rows.append(row)
    ink = logo['ink']
    return [(f'path {ink} ' if i == 0 else 'path+ ') + ' '.join(r) for i, r in enumerate(rows)]


def legend_overlay(src):
    """A card designed from a table: legends over the keys, by key name."""
    colors = src['colors']
    weight = src.get('weight', 'bold')
    lines = [f'# {src["name"]} keyboard card for the HP-75.', *(f'# {c}' for c in src.get('comments', [])),
             'overlay 1', f'name "{src["name"]}"', 'family hp75', f'source "{src["source"]}"']
    for ink in ('primary', 'alternate', 'shift'):
        lines.append(f'color {ink} {colors[ink]}')
    lines.append(f'plate {colors["plate"]} edge {colors["plate"]}')
    lines.append('')
    for group in src['legends']:
        if group.get('comment'):
            lines.append(f'# {group["comment"]}')
        for item in group['items']:
            name, text, ink = item['key'], item['text'], item['ink']
            size = item.get('size', group.get('size', 16))
            dx = item.get('dx', 0.5)
            dy = item.get('dy', group.get('dy', -0.4))
            align = item.get('align', 'center')
            lines.append(f'text {code(name)} {num(dx)} {num(dy)} {num(size)} {ink} {align} {weight} "{text}"')
    return '\n'.join(lines) + '\n'


def render(path):
    src = json.loads(path.read_text(encoding='utf-8'))
    return src['file'], (legend_overlay(src) if 'legends' in src else scan_overlay(src))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    bad = 0
    for path in sorted(SRC.glob('*.json')):
        stem, text = render(path)
        target = OUT / f'{stem}.nov'
        if args.check:
            if not target.exists() or target.read_text(encoding='utf-8') != text:
                print(f'{target.relative_to(ROOT)} differs from {path.relative_to(ROOT)}')
                bad += 1
        else:
            target.write_text(text, encoding='utf-8')
            print(f'wrote {target.relative_to(ROOT)}')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
