#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Vector HP-67/97 cards: measure the per-card parts of
pacs/card-vector/<collection>.cards on the original manual scans.

Each side's titles, printed ID and labels are transcribed by hand (the .cards
files). This tool adds what is measured on the side's scan (the card-art sidecar
in pacs/card-art names the manual, page, render scale, deskew and crop):

  badge:, title-center:, id-right:, id-shift:, title-shift:  an HP-65 card's layout;
  graphic:  a label printed as a drawing (a circuit, the Triangle Solutions
            diagram), traced from the scan: marching squares on the ink's grey
            level at twice the extraction scale, Douglas-Peucker to 0.4 px,
            in 1/10000 of the card's width (both axes), even-odd filled.

    card_vector.py measure [COLLECTION...]   rewrite the measured lines in place
    card_vector.py check [COLLECTION...]     fail when a measured line is stale
    card_vector.py codes                     check every pac: and card: line (no scans needed)

An HP-67/97 side's white squares along the top edge are not measured: they print the card's
code, N = 40 pac + card (native/card_vector.h, pacs/card-vector/README.md), and the side's
"pac:" and "card:" lines give it. measure and check read the code off the scan and fail when
it is not the side's.
    card_vector.py gallery DIR [RENDERER]    each side's scan above its drawn card, at 1x and
                                             2x (np-card-vector-render), and all-1x.png
    card_vector.py sheets DIR COLLECTION [--all]
                                             transcription sheets: five sides each, scan above
                                             drawing (draft sides only, unless --all)
    card_vector.py draft COLLECTION...       add a "status: draft" block for every side not yet
                                             in the collection's .cards, from the catalog
    card_vector.py glyphs [COLLECTION...]    characters the card fonts compiled into the renderer
                                             (native/card_fonts.c) cannot draw

A side is staged for the apps (tools/card_pac_assets.py) once its block has no
"status: draft": its transcription matches its scan, or it has no usable scan and
its block says "source: catalog".

The manuals are the pinned ones (tools/fetch_pac_manuals.py).
"""
import io
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import card_art_corpus as corpus  # noqa: E402

DATA = ROOT / 'pacs/card-vector'
UNIT = 10000          # coordinates: 1/10000 of the card's width
TRACE_ZOOM = 2        # graphics are traced at twice the extraction scale
INK = 0.43            # grey level (0-1) of the ink edge: between the black card and its inks


def parse(path):
    """[(side, [lines])] of a .cards file; lines keep their order."""
    sides, cur = [], None
    for line in path.read_text(encoding='utf-8').splitlines():
        m = re.match(r'\[(.+)\]$', line)
        if m:
            cur = (m.group(1), [])
            sides.append(cur)
        elif cur is not None and line.strip():
            cur[1].append(line)
    return sides


def sidecar(collection, side):
    inv = {(s['collection'], s['id']): s for s in corpus.json.loads((ROOT / 'pacs/card-art/inventory.json').read_text())['sides']}
    s = inv[(collection, side)]
    manual = corpus.json.loads((ROOT / 'pacs/card-art/inventory.json').read_text())['manuals'][s['manual']]
    image = next(c for c in manual['card_images'] if c['name'] == s['image'])
    art_path = ROOT / 'pacs/card-art' / collection / (s['file'] + '.art.xml')
    if s['status'] == 'art' and art_path.is_file():
        art = ET.parse(art_path).getroot().attrib
        anchors = ET.parse(ROOT / 'pacs/card-art' / collection / (s['file'] + '.art-anchors.xml')).getroot()
        return s, art, anchors, image
    # A side whose card image was found but whose layout the anchors contract cannot express (status
    # "image-unusable"): the same render recipe, taken from the manual's card image record, and no
    # anchor regions (its graphics are traced from "trace: box X Y W H" boxes instead).
    sources = {v[0]: v for v in corpus.manual_sources().values()}
    art = {'source-sha256': sources[manual['path']][2], 'render-scale': str(image['render_scale']),
           'page': str(image['page']), 'deskew-millidegrees': str(image['deskew_millidegrees']),
           'crop': ','.join(str(v) for v in image['crop'])}
    if image.get('rotate'):
        art['rotate'] = str(image['rotate'])
    return s, art, ET.Element('card-art-anchors'), image


_pages = {}


class MissingManual(Exception):
    """A pinned manual (gitignored; tools/fetch_pac_manuals.py) is not in this tree."""

WRONG_CODES = []      # sides whose scan prints another code than their pac: and card: lines give


def render(art, zoom):
    """The card crop, RGB, rendered at zoom times its extraction scale."""
    path = {v[2]: v for v in corpus.manual_sources().values()}[art['source-sha256']][0]
    if not (ROOT / path).is_file():
        raise MissingManual(path)
    scale = int(art['render-scale']) * zoom
    key = (path, art['page'], scale)
    if key not in _pages:
        if len(_pages) > 6:
            _pages.clear()
        with tempfile.TemporaryDirectory(prefix='np-card-vector-') as d:
            subprocess.run(['pdftoppm', '-f', art['page'], '-l', art['page'], '-scale-to', str(scale), '-png',
                            '-singlefile', str(ROOT / path), d + '/p'], check=True, timeout=600)
            _pages[key] = Image.open(d + '/p.png').convert('RGB')
    im = _pages[key]
    milli = int(art['deskew-millidegrees'])
    if milli:
        im = im.rotate(milli / 1000, resample=Image.BICUBIC, fillcolor=(255, 255, 255))
    x, y, w, h = (int(v) * zoom for v in art['crop'].split(','))
    crop = im.crop((x, y, x + w, y + h))
    if art.get("rotate") == "180":   # a card printed upside down (none now; SD-12B turns in the renderer)
        crop = crop.transpose(Image.Transpose.ROTATE_180)
    return crop


# The code squares (native/card_vector.h NP_CARD_CODE_*), in card units, and each pac's number.
CODE_PLACES, CODE_LEFT, CODE_PITCH = 13, 897, 427.2
PACS = {'standard': 0, 'stat1': 1, 'math': 2, 'ee1': 3, 'business': 4, 'me1': 5, 'clinical': 6,
        'surveying': 7, 'games': 8, 'ce1': 9, 'navigation': 10}


def pac_number(collection):
    """The pac number a collection's cards print in their code, or None (HP-65, Users' Library)."""
    m = re.match(r'cards-hp(?:67-97|67|97)-(.+)$', collection)
    return PACS.get(m.group(1)) if m else None


def code_marks(crop):
    """Left edges, as fractions of the crop's width, of the white squares along the card's top edge:
    a run of white where the black stock should be, just below the edge (a line fitted to where each column's
    stock starts), with stock below and on both sides, deeper than the edge is ragged. A square may be open
    at the top, cut by the crop, or closed by a hairline of stock."""
    g = np.asarray(crop.convert('L')).astype(float) / 255
    h, w = g.shape
    dark = g[:int(0.2 * h)] < 0.35
    first = np.where(dark.any(0), dark.argmax(0), dark.shape[0]).astype(float)
    xs = np.arange(int(0.12 * w), int(0.95 * w))
    keep = np.ones(len(xs), bool)
    for _ in range(4):
        a, b = np.polyfit(xs[keep], first[xs][keep], 1)
        keep = np.abs(first[xs] - (a * xs + b)) <= 2
    x0, x1 = int(0.03 * w), int(0.7 * w)
    depth, open_ = np.zeros(w), np.zeros(w, bool)
    for x in range(x0, x1):
        top = max(0, int(round(a * x + b)))
        white = g[top:top + int(0.15 * h), x] > 0.6
        # the longest white run starting at the edge (open, or under a thin band of stock), not the lettering below
        band = np.concatenate(([False], white, [False])).astype(int)
        edges = np.flatnonzero(np.diff(band)).reshape(-1, 2)
        runs = [(e - s, s, e) for s, e in edges if s <= max(2, 0.035 * h)]
        if runs:
            n, s, e = max(runs)
            open_[x] = e >= len(white)     # no stock below: the chamfered corner, or off the card
            depth[x] = 0 if open_[x] else n

    def squares(white):
        """Runs of white columns a square wide, with stock below and on both sides (not the chamfer)."""
        out, x = [], x0
        while x < x1:
            if white[x]:
                s = x
                while x < x1 and white[x]:
                    x += 1
                if s > x0 and x < x1 and not open_[s - 1] and not open_[x] and 0.004 * w <= x - s <= 0.03 * w:
                    out.append((s, x))
            x += 1
        return out
    # A square is white deeper than a ragged or bleeding edge: at least 0.35 as deep as the scan's deepest
    # squares (a scan that clips the top edge at a slant leaves them shallower from left to right).
    first_pass = [depth[s:e].max() for s, e in squares(depth >= 2)]
    if not first_pass:
        return []
    return [s / w for s, e in squares(depth >= max(2, 0.35 * max(first_pass)))]


def scan_code(crop):
    """The code N the scan's squares print, or None. The first square is the start; the others fall on a
    pitch fitted to the scan (a page's crop may not be the card's exact width), the nearest to the template's
    that puts every square on a place within a fifth of a pitch."""
    marks = code_marks(crop)
    if not marks:
        return None
    rel = [m - marks[0] for m in marks[1:]]
    nominal = CODE_PITCH / UNIT
    for p in sorted(np.arange(0.85 * nominal, 1.15 * nominal, 0.0005 * nominal), key=lambda p: abs(p - nominal)):
        places = [r / p for r in rel]
        if all(abs(v - round(v)) < 0.2 and 1 <= round(v) < CODE_PLACES for v in places):
            q = {round(v) for v in places}
            d = [sum(1 << b for b in range(4) if 1 + 4 * k + b in q) for k in range(3)]
            return None if max(d) > 9 else d[2] * 100 + d[1] * 10 + d[0]
    return None


def side_code(lines):
    """N from a side's "pac:" and "card:" lines, or None."""
    v = {l.split(':', 1)[0]: l.split(':', 1)[1].strip() for l in lines if l.startswith(('pac:', 'card:'))}
    return 40 * int(v['pac']) + int(v['card']) if 'pac' in v and 'card' in v else None


def codes():
    """Every pac: and card: line: the collection's pac, a card from 1 to 39, every HP-67/97 pac side coded,
    and one code for each printed ID. A Users' Library card carries a code only where its book prints an HP pac's
    own card, and then it is a code a pac side carries. No scans needed."""
    bad, by_id, reused = [], {}, []
    for f in sorted(DATA.glob('*.cards')):
        pac = pac_number(f.stem)
        for side, lines in parse(f):
            v = {l.split(':', 1)[0]: l.split(':', 1)[1].strip() for l in lines if l.startswith(('pac:', 'card:', 'id:'))}
            if pac is None:
                if f.stem.startswith('cards-hp67-97-ul-') and ('pac' in v or 'card' in v):
                    reused.append((f.stem, side, v.get('pac', ''), v.get('card', '')))
                elif 'pac' in v or 'card' in v:
                    bad.append(f'{f.stem}/{side}: a code on a card that prints none')
                continue
            if not (v.get('pac', '').isdigit() and v.get('card', '').isdigit()):
                bad.append(f'{f.stem}/{side}: no pac: and card:')
                continue
            if int(v['pac']) != pac:
                bad.append(f'{f.stem}/{side}: pac {v["pac"]}, but {f.stem} is pac {pac}')
            if not 1 <= int(v['card']) <= 39:
                bad.append(f'{f.stem}/{side}: card {v["card"]} is not 1-39')
            if v.get('id'):
                by_id.setdefault((pac, v['id']), set()).add(int(v['card']))
    bad += [f'pac {pac} {i}: cards {sorted(c)}' for (pac, i), c in sorted(by_id.items()) if len(c) > 1]
    pac_codes = {(p, c) for (p, _i), cs in by_id.items() for c in cs}
    bad += [f'{stem}/{side}: pac {p} card {c} is no pac card\'s code' for stem, side, p, c in reused
            if not (p.isdigit() and c.isdigit() and (int(p), int(c)) in pac_codes)]
    for b in bad:
        print('FAIL', b)
    print(f'{"FAIL" if bad else "PASS"} card codes: {sum(1 for _ in by_id)} printed IDs, {len(reused)} Users\' Library sides'
          ' that are pac cards')
    return 1 if bad else 0


def contours(g, level):
    """Closed contours of g > level by marching squares (sub-pixel)."""
    p = np.pad(g, 1, constant_values=0.0)
    ink = (p > level).astype(np.uint8)
    cases = (ink[:-1, :-1] << 3) | (ink[:-1, 1:] << 2) | (ink[1:, 1:] << 1) | ink[1:, :-1]
    # Top, right, bottom, left offsets and directed segments. The two
    # ambiguous cases keep the original order so serialized paths stay exact.
    edges = ((0, 0, 0, 1), (0, 1, 1, 1), (1, 0, 1, 1), (0, 0, 1, 0))
    table = ((), ((3, 2),), ((2, 1),), ((3, 1),), ((1, 0),),
             ((3, 0), (1, 2)), ((2, 0),), ((3, 0),), ((0, 3),),
             ((0, 2),), ((0, 1), (2, 3)), ((0, 1),), ((1, 3),),
             ((1, 2),), ((2, 3),), ())

    def edge(y, x, side):
        ay, ax, by, bx = edges[side]
        y, x, y2, x2 = y + ay, x + ax, y + by, x + bx
        a, b = p[y, x], p[y2, x2]
        t = 0.5 if a == b else (level - a) / (b - a)
        return (round(x + (x2 - x) * t - 1, 4), round(y + (y2 - y) * t - 1, 4))

    segs = {}
    ys, xs = np.nonzero((cases != 0) & (cases != 15))
    for y, x in zip(ys.tolist(), xs.tolist()):
        for a, b in table[cases[y, x]]:
            segs[edge(y, x, a)] = edge(y, x, b)
    loops = []
    while segs:
        start, nxt = segs.popitem()
        loop = [start, nxt]
        while nxt in segs:
            nxt = segs.pop(nxt)
            loop.append(nxt)
        if len(loop) > 3:
            loops.append(loop)
    return loops


def simplify(points, tol):
    if len(points) < 3:
        return points
    a, b = np.array(points[0]), np.array(points[-1])
    d = b - a
    n = np.hypot(*d) or 1.0
    dist = [abs(d[0] * (a[1] - q[1]) - d[1] * (a[0] - q[0])) / n for q in points[1:-1]]
    i = int(np.argmax(dist)) + 1 if dist else 0
    if dist and dist[i - 1] > tol:
        return simplify(points[:i + 1], tol)[:-1] + simplify(points[i:], tol)
    return [points[0], points[-1]]


THIN_ZOOM, THIN_INK = 4, 0.24   # "trace: ... thin": thin or dim strokes, traced finer and lower


def trace(crop, box, card_w, color, level=INK, dark=False, exclude_tab=False):
    """Even-odd path ("M x y L ... Z") of the ink inside box (crop pixels), in the
    card's ink for that row: gold for the f row, white for the title and keys
    (dark: the HP-65's black ink on its white card)."""
    x0, y0, x1, y1 = box
    rgb = np.asarray(crop).astype(float) / 255
    # inks are bright (white, gold) on the black HP-67/97 card, dark on the HP-65's white one
    g = (1 - rgb.min(2) if dark else rgb.max(2))[y0:y1, x0:x1]
    parts = []
    for loop in contours(g, level):
        # A closed loop's ends coincide: split it at its farthest point first.
        far = max(range(len(loop)), key=lambda i: (loop[i][0] - loop[0][0]) ** 2 + (loop[i][1] - loop[0][1]) ** 2)
        pts = simplify(loop[:far + 1], 0.4)[:-1] + simplify(loop[far:], 0.4)[:-1]
        if len(pts) < 3:
            continue
        points = [(round((px + x0) / card_w * UNIT), round((py + y0) / card_w * UNIT)) for px, py in pts]
        if exclude_tab:
            xs, ys = zip(*points)
            # The exposed lower-right tab in some scans merges into the
            # label crop. A contour touching that physical edge is stock.
            if min(xs) >= 9000 and max(xs) >= 9990 and min(ys) >= 970 and max(ys) >= 1440:
                continue
        first, *rest = [f'{x} {y}' for x, y in points]
        cmd = ['M', first, 'L ' + ' '.join(rest), 'Z']
        parts.append(' '.join(cmd))
    return color, ' '.join(parts)


def title65_box(crop):
    """The HP-65 title's ink box: the title band, from the badge to the gap before the ID."""
    g = np.asarray(crop.convert('L')).astype(float) / 255
    h, w = g.shape
    y0, y1, x0 = int(0.06 * h), int(0.50 * h), int(0.065 * w)
    cols = title_band_columns(g[y0:y1, x0:int(0.97 * w)] < 0.5, w, x0)
    gaps = [i for i in range(1, len(cols)) if cols[i] - cols[i - 1] >= 0.03 * w]
    right = cols[gaps[-1] - 1] + 3 if gaps else int(0.66 * w)
    return [max(0, cols[0] - 3) if len(cols) else x0, y0, int(right), y1]


def boxes(spec, anchors, image, crop, zoom, hp65=False):
    """Crop-pixel box of a 'title' or 'f/n KEY' graphic."""
    w = crop.width
    if spec == 'title' and hp65:
        return title65_box(crop)
    if spec == 'title':    # the title area: the strip, widened to the badge, the code squares and the
        t = image['title_strip']   # label rows (a drawn title can overhang it), short of the printed ID
        h = crop.height
        return [min(t[0] * zoom, int(0.065 * w)), min(t[1] * zoom, int(0.085 * h)),
                min(max((t[0] + t[2]) * zoom, int(0.755 * w)), int(0.755 * w)), max((t[1] + t[3]) * zoom, int(0.47 * h))]
    if spec.startswith('label '):
        # "label ROW X0 X1 [GAP [TOP]]": the ink cluster in the label row (f gold, n white; the HP-65's one row is n) that
        # holds columns X0..X1 (crop pixels at the extraction scale), grown outwards until a gap of GAP px (14)
        parts = spec.split()
        row, x0, x1 = parts[1], int(parts[2]) * zoom, int(parts[3]) * zoom
        gapx = int(parts[4]) if len(parts) > 4 else 14
        top_pct = int(parts[5]) if len(parts) > 5 else None   # the band's top, percent of the card's height
        h = crop.height
        band = {('f', False): (0.46, 0.70), ('n', False): (0.70, 0.95), ('n', True): (0.44, 0.92)}[(row, hp65)]
        y0, y1 = int((top_pct / 100 if top_pct else band[0]) * h), int(band[1] * h)
        rgb = np.asarray(crop).astype(float) / 255
        ink = (rgb.min(2) < 0.5) if hp65 else (rgb.max(2) > 0.43)
        cols = ink[y0:y1].any(0)
        if hp65:
            cols[:int(0.075 * crop.width)] = False    # the badge and the card's edge
            cols[int(0.945 * crop.width):] = False
        gap = gapx * zoom
        idx = np.flatnonzero(cols)
        groups, start = [], 0
        for k in range(1, len(idx) + 1):
            if k == len(idx) or idx[k] - idx[k - 1] > gap:
                groups.append((int(idx[start]), int(idx[k - 1])))
                start = k
        hit = [g for g in groups if g[1] >= x0 and g[0] <= x1]
        if not hit:
            raise ValueError(f'no ink in the label row between {x0} and {x1}')
        lo, hi = min(g[0] for g in hit), max(g[1] for g in hit)
        rows = np.flatnonzero(ink[y0:y1, lo:hi + 1].any(1))
        return [max(0, lo - 3), y0 + int(rows.min()) - 3, min(len(cols), hi + 4), y0 + int(rows.max()) + 4]
    if spec.startswith('box '):   # "box X Y W H": crop pixels at the extraction scale
        x, y, bw, bh = (int(v) * zoom for v in spec.split()[1:5])
        return [max(0, x), max(0, y), min(w, x + bw), y + bh]
    row, key = spec.split()
    r = next(r for r in anchors.findall('region') if r.get('key') == key and r.get('row') == ('normal' if row == 'n' else 'shifted'))
    x, y, rw, rh = (int(r.get(k)) * zoom for k in ('x', 'y', 'w', 'h'))
    return [max(0, x - 2), max(0, y - 2), min(w, x + rw + 2), y + rh + 2]


def has_scan(collection, side):
    s = next((s for s in inventory() if s['collection'] == collection and s['id'] == side), None)
    return bool(s) and s['status'] in ('art', 'image-unusable', 'image-supplied', 'image-located') \
        and not frozen(collection, side)


_frozen = None


def frozen(collection, side):
    """A side measured on a card scan that is not kept in the repository (its card image records
    "scan"): its measured lines stay as committed, and it has no picture to show beside its drawing."""
    global _frozen
    if _frozen is None:
        data = corpus.json.loads((ROOT / 'pacs/card-art/inventory.json').read_text())
        scans = {(name, c['name']) for name, manual in data['manuals'].items()
                 for c in manual['card_images'] if c.get('scan')}
        _frozen = {(s['collection'], s['id']) for s in data['sides'] if (s.get('manual'), s.get('image')) in scans}
    return (collection, side) in _frozen


_inventory = None


def inventory():
    global _inventory
    if _inventory is None:
        _inventory = corpus.json.loads((ROOT / 'pacs/card-art/inventory.json').read_text())['sides']
    return _inventory


def title_band_columns(ink, w, x0):
    """Ink columns of the HP-65 title band (title and printed ID): the band's
    columns from x0, without clusters that start right of 0.935 of the width
    (the edge name down the right edge, its superscripts, the badge's ink)."""
    cols = np.flatnonzero(ink.any(0)) + x0
    runs, start = [], 0
    for i in range(1, len(cols) + 1):
        if i == len(cols) or cols[i] - cols[i - 1] > 0.006 * w:
            runs.append(cols[start:i])
            start = i
    keep = [r for r in runs if len(r) and r[0] <= 0.935 * w]
    return np.concatenate(keep) if keep else np.array([], int)


def runs(a):
    idx = np.flatnonzero(a)
    out = []
    for k, v in enumerate(idx):
        if k == 0 or v != idx[k - 1] + 1:
            out.append([int(v), int(v)])
        else:
            out[-1][1] = int(v)
    return out


# Collections whose cards print the ID and the title higher than the template: the whole Finance Pac (measured on
# its cards, 600 dpi scans of FIN 1-16A/20A/25A/38A among them). Elsewhere the measurement is not trusted.
SHIFTED_TOP = ('cards-hp65-finance',)


def hp65_layout(crop, image, zoom, two_line=False, shifted=False):
    """The HP-65 card's per-card layout, measured on its scan (black ink on white):
    the badge's end, the title's center and the printed ID's right edge."""
    g = np.asarray(crop.convert('L')).astype(float) / 255
    h, w = g.shape
    ink = g < 0.5
    left = ink[int(0.45 * h):int(0.9 * h), int(0.012 * w):int(0.06 * w)].mean() > 0.05
    if image.get('scan'):
        # A tight scan (600 dpi crops): the card's outline lies at the crop's edges, so compare the two ends' badge areas.
        rows = slice(int(0.50 * h), int(0.86 * h))
        left = ink[rows, int(0.024 * w):int(0.054 * w)].mean() > ink[rows, int(0.944 * w):int(0.974 * w)].mean()
    x0 = int(0.07 * w)
    cols = title_band_columns(ink[int(0.10 * h):int(0.48 * h), x0:int(0.97 * w)], w, x0)
    out = ['badge: ' + ('left' if left else 'right')]
    if len(cols):
        # The title and the printed ID are split at the last gap of 3% of the width.
        gaps = [i for i in range(1, len(cols)) if cols[i] - cols[i - 1] >= 0.03 * w]
        if gaps:
            k = gaps[-1]
            out.append(f'title-center: {round((cols[0] + cols[k - 1] + 1) / 2 / w * UNIT)}')
        out.append(f'id-right: {round((cols[-1] + 1) / w * UNIT)}')
        # The printed ID's and (one-line) title's baselines, when the card prints them away from the template's
        # (0.40 and 0.365 of the height): Finance cards print both higher.
        k = gaps[-1] if gaps else None
        if k is not None and shifted:
            top, bot = int(0.05 * h), int(0.62 * h)
            idr = [r for r in runs(ink[top:bot, int(cols[k]):int(cols[-1]) + 1].any(1)) if r[1] - r[0] >= 0.10 * h]
            if idr:
                shift = round(((idr[0][1] + top) / h - 0.40) * UNIT)
                if abs(shift) > 300:
                    out.append(f'id-shift: {shift}')
            if not two_line:
                tr = [r for r in runs(ink[top:int(0.52 * h), int(cols[0]):int(cols[k - 1]) + 1].any(1)) if r[1] - r[0] >= 0.07 * h]
                if tr:
                    shift = round(((tr[0][1] + top) / h - 0.365) * UNIT)
                    if abs(shift) > 300:
                        out.append(f'title-shift: {shift}')
    return out


def patched(im, lines, zoom):
    """The scan with each "patch: X Y W H from X2 Y2 [turned]" applied (crop pixels at the extraction scale):
    the W x H box at (X2, Y2), turned 180 degrees when asked, pasted over the box at (X, Y). SD-12B's
    upside-down row is traced from its upright row's clean arrows, its own being misregistered."""
    for line in lines:
        m = re.match(r'patch: (\d+) (\d+) (\d+) (\d+) from (\d+) (\d+)( turned)?\s*$', line)
        if m:
            x, y, w, h, sx, sy = (int(v) * zoom for v in m.groups()[:6])
            piece = im.crop((sx, sy, sx + w, sy + h))
            im.paste(piece.transpose(Image.Transpose.ROTATE_180) if m.group(7) else piece, (x, y))
    return im


def measured(collection, side, lines):
    if not has_scan(collection, side):
        return []
    s, art, anchors, image = sidecar(collection, side)
    crop = patched(render(art, TRACE_ZOOM).copy(), lines, TRACE_ZOOM)
    if 'template: hp65' in lines:
        out = hp65_layout(crop, image, TRACE_ZOOM, any(l.startswith('title:') and '\\\\' in l for l in lines), collection in SHIFTED_TOP)
    else:
        out = []
        code, printed = side_code(lines), scan_code(crop)
        if code is not None and printed != code:
            WRONG_CODES.append(f'{collection}/{side}: the scan prints code {printed}, the side says {code} '
                               f'(pac {code // 40}, card {code % 40})')
    for line in lines:
        if line.startswith('trace: '):
            spec = line[7:]
            fine = spec.endswith(' fine')     # fainter strokes still (a hairline circuit): traced as thin, at a lower level
            spec = spec[:-5] if fine else spec
            thin = fine or spec.endswith(' thin')
            spec = spec[:-5] if spec.endswith(' thin') else spec
            # "f KEY rows": a drawing whose scan region holds both label rows (a card the manual printed all
            # in gold), split by row after tracing: the f row's part gold, the key row's white
            rows = spec.endswith(' rows')
            spec = spec[:-5] if rows else spec
            boxed_gold = spec.startswith(('box ', 'label ')) and spec.endswith(' gold')    # "box X Y W H gold": a boxed trace in gold
            spec = spec[:-5] if boxed_gold else spec
            gold = boxed_gold or spec.startswith('f ') or (spec == 'title' and 'title-color: gold' in lines)
            hp65 = 'template: hp65' in lines
            zoom = THIN_ZOOM if thin else TRACE_ZOOM
            source = patched(render(art, zoom).copy(), lines, zoom) if thin else crop
            color, path = trace(source, boxes(spec, anchors, image, source, zoom, hp65), source.width,
                                 'black' if hp65 else 'gold' if gold else 'white',
                                 ((1 - 0.7 if hp65 else THIN_INK * 0.7) if fine else (1 - 0.55 if hp65 else THIN_INK)) if thin else (1 - 0.5 if hp65 else INK),
                                 dark=hp65, exclude_tab=not hp65 and spec.startswith('label n '))
            if rows:
                split = 0.70 * source.height / source.width * UNIT      # the key row's band starts at 0.70 of the height
                subs = ['M' + sub for sub in path.split('M') if sub.strip()]
                low = lambda sub: max(int(v) for v in re.findall(r'-?\d+', sub)[1::2]) >= split  # noqa: E731  (x y pairs)
                key = spec.split()[1]
                out.append(f"graphic: f {key} gold {' '.join(x.strip() for x in subs if not low(x))}")
                out.append(f"graphic: n {key} white {' '.join(x.strip() for x in subs if low(x))}")
                continue
            # a boxed trace is painted by the renderer as a card-level ("title") graphic in its own color
            out.append(f"graphic: {'title' if spec.startswith(('box ', 'label ')) else spec} {color} {path}")
    return out


def diagram_lines(lines):
    import card_diagrams
    import card_printed_diagrams

    out = []
    for line in lines:
        if line.startswith('diagram: '):
            name = line[9:].strip()
            if name in card_printed_diagrams.NAMES:
                out.extend(card_printed_diagrams.lines(name))
            else:
                out.append(f'graphic: title white {card_diagrams.path(name)}')
    return out


def rewrite(path, check=False):
    text = path.read_text(encoding='utf-8')
    head = text.split('\n[', 1)[0]
    out = [head.rstrip('\n')]
    stale = False
    for side, lines in parse(path):
        if frozen(path.stem, side):
            # Nothing to re-measure it on; its generated diagrams must still be there.
            missing = [l for l in diagram_lines(lines) if l not in lines]
            if missing and not check:
                raise ValueError(f'{path.name} {side}: a diagram changed on a side that cannot be re-measured')
            stale = stale or bool(missing)
            out += ['', f'[{side}]'] + lines
            continue
        # A measured line set by hand ("# by hand" after it) is kept, and not measured.
        manual = {l.split(':', 1)[0] for l in lines if l.rstrip().endswith('# by hand')}
        keep = [l for l in lines if not l.startswith(('graphic:', 'legend:', 'badge:', 'title-center:', 'id-right:', 'id-shift:', 'title-shift:'))
                or l.split(':', 1)[0] in manual]
        generated = measured(path.stem, side, keep) + diagram_lines(keep)
        out += ['', f'[{side}]'] + keep + [l for l in generated if l.split(':', 1)[0] not in manual]
    new = '\n'.join(out) + '\n'
    if check:
        return new == text and not stale
    path.write_text(new, encoding='utf-8')
    return True


def gallery(out, renderer):
    out.mkdir(parents=True, exist_ok=True)
    sheet = []
    for f in sorted(DATA.glob('*.cards')):
        for side, _ in parse(f):
            s, art, anchors, image = sidecar(f.stem, side)
            for zoom in (1, 2):
                scan = render(art, zoom)
                with tempfile.TemporaryDirectory(prefix='np-card-vector-') as d:
                    subprocess.run([str(renderer), str(f), side, str(scan.width), d + '/v.png', 'ffffff'], check=True, timeout=120)
                    drawn = Image.open(d + '/v.png').convert('RGB')
                gap = 6 * zoom
                im = Image.new('RGB', (scan.width, scan.height + gap + drawn.height), 'white')
                im.paste(scan, (0, 0))
                im.paste(drawn, (0, scan.height + gap))
                im.save(out / f'{f.stem}__{side}-{zoom}x.png', optimize=True)
                if zoom == 1:
                    sheet.append(im)
    w = max(i.width for i in sheet)
    all1 = Image.new('RGB', (w, sum(i.height + 14 for i in sheet)), 'white')
    y = 0
    for i in sheet:
        all1.paste(i, (0, y))
        y += i.height + 14
    all1.save(out / 'all-1x.png', optimize=True)
    print(f'{len(sheet)} sides: {out}')


def catalog(collection):
    """{card id: (title, [A-E labels])} from the collection's manifest."""
    out = {}
    lib = ET.parse(ROOT / 'pacs' / collection / 'manifest.xml').getroot()
    for card in lib.findall('card'):
        labels = {l.get('key'): (l.text or '').strip() for l in card.findall('label')}
        out[card.findtext('id')] = (card.findtext('title') or '', [labels.get(k, '') for k in 'ABCDE'])
    return out


def plain(label):
    """A catalog label in .cards form: arrows as printed, no spaces round them."""
    label = re.sub(r'\s*(->|→)\s*', '→', label)
    label = re.sub(r'\s*(<->|↔)\s*', '⇔', label)
    return label.replace('|', '/')


def split_label(label):
    """(gold, white) parts of a catalog label: its "f: ..." lines are the gold row."""
    gold, white = [], []
    label = label.replace('; f:', '\nf:')   # the catalog also writes "WHITE; f: GOLD" on one line
    for line in label.splitlines():
        line = line.strip()
        (gold if line.startswith('f:') else white).append(line[2:].strip() if line.startswith('f:') else line)
    return ' '.join(gold), ' '.join(white)


def draft(collection):
    path = DATA / f'{collection}.cards'
    done = {side for side, _ in parse(path)} if path.is_file() else set()
    cards = catalog(collection)
    sides = [s for s in inventory() if s['collection'] == collection]
    by_printed = {}
    for s in inventory():
        if s['status'] == 'art' and s.get('printed_id'):
            by_printed.setdefault(re.sub(r'\s+', '', s['printed_id']).upper(), []).append(f"{s['collection']}/{s['id']}")
    blocks = []
    for s in sides:
        if s['id'] in done or s['id'] not in cards:
            continue
        title, labels = cards[s['id']]
        title = re.sub(r'\s*\((side|card) \d/\d\)\s*$', '', title).upper()
        hp65 = 'hp65' in collection
        printed = (s.get('printed_id') or '').strip() if hp65 else re.sub(r'\s+', '', s.get('printed_id') or '')
        printed = printed or s['id']
        lines = [f"[{s['id']}]", 'status: draft'] + (['template: hp65'] if hp65 else [])
        if s['status'] != 'art':
            others = [o for o in by_printed.get(printed.upper(), []) if not o.startswith(collection + '/')]
            lines.append('source: catalog' + (f'  # scanned elsewhere: {", ".join(others)}' if others else ''))
        if hp65:   # one row; a label's second line follows "\\\\"
            if labels[0].startswith('* '):   # the "*" printed left of key A
                labels = [labels[0][2:]] + labels[1:]
                lines.append('star: yes')
            lines += [f'id: {printed}', f'title: {title}', 'edge: ',
                      'n: ' + '|'.join('\\\\'.join(plain(x) for x in l.splitlines()) for l in labels)]
        else:
            rows = [split_label(l) for l in labels]
            lines += [f'id: {printed}', f'title: {title}', 'f: ' + '|'.join(plain(f) for f, n in rows),
                      'n: ' + '|'.join(plain(n) for f, n in rows)]
        blocks.append('\n'.join(lines))
    if not blocks:
        return 0
    head = '' if path.is_file() else ((HEADER65 if 'hp65' in collection else HEADER) + '\n')
    with path.open('a', encoding='utf-8') as f:
        f.write(head + ''.join('\n' + b + '\n' for b in blocks))
    return len(blocks)


HEADER = ("# HP-67/97 cards drawn as vector art (README.md). Titles, printed IDs and labels as\n"
          "# printed on the card, transcribed from the manual scans (pacs/card-art sidecars name each scan).\n"
          "# Two spaces where the card prints a wide gap; ➔ where it prints the large arrow. Markup: _{sub} ^{sup}\n"
          "# \\bar{x} \\vec{V} \\hat{V}; \"|\" separates keys A-E; f: is the gold (shifted) row, n: the white row.\n"
          "# pac: and card: give the code the white squares along the top edge print (README.md);\n"
          "# graphic lines are measured on the scan by tools/card_vector.py.")


HEADER65 = ("# HP-65 cards drawn as vector art (README.md): black ink on a white card. Title,\n"
            "# printed ID, the short name down the right edge (edge:) and the A-E labels as printed on the\n"
            "# card, transcribed from the manual scans. A label's second line follows \\\\; \\box{x} is a boxed\n"
            "# label. Markup: _{sub} ^{sup} \\bar{x} \\vec{V} \\hat{V}. badge:, title-center: and id-right: are\n"
            "# measured on the scan by tools/card_vector.py.")


def pair(collection, side, renderer, zoom=1):
    s, art, anchors, image = sidecar(collection, side)
    scan = render(art, zoom)
    with tempfile.TemporaryDirectory(prefix='np-card-vector-') as d:
        subprocess.run([str(renderer), str(DATA / f'{collection}.cards'), side, str(scan.width), d + '/v.png', 'ffffff'],
                       check=True, timeout=120)
        drawn = Image.open(d + '/v.png').convert('RGB')
    im = Image.new('RGB', (scan.width, scan.height + 6 + drawn.height), 'white')
    im.paste(scan, (0, 0))
    im.paste(drawn, (0, scan.height + 6))
    return im


def sheets(out, collection, renderer, everything=False):
    from PIL import ImageDraw
    out.mkdir(parents=True, exist_ok=True)
    todo = [side for side, lines in parse(DATA / f'{collection}.cards')
            if has_scan(collection, side) and (everything or 'status: draft' in lines)]
    made = []
    for n in range(0, len(todo), 5):
        pairs = [(side, pair(collection, side, renderer)) for side in todo[n:n + 5]]
        w = max(im.width for _, im in pairs)
        sheet = Image.new('RGB', (w, sum(im.height + 30 for _, im in pairs)), 'white')
        draw, y = ImageDraw.Draw(sheet), 0
        for side, im in pairs:
            draw.text((4, y + 4), f'[{side}]', fill=(200, 0, 0))
            sheet.paste(im, (0, y + 24))
            y += im.height + 30
        name = out / f'{collection}-{n // 5 + 1:02d}.png'
        sheet.save(name, optimize=True)
        made.append(name.name)
    print(f'{len(todo)} sides on {len(made)} sheets in {out}')
    return made


def glyphs(collections):
    # The fonts the renderer draws with: the subsets compiled into native/card_fonts.c
    # (tools/subset_card_fonts.py). A character outside them is not drawn.
    import io
    from fontTools.ttLib import TTFont
    source = (ROOT / 'native/card_fonts.c').read_text()
    have = set()
    for name in ('np_card_font_heros', 'np_card_font_dejavu'):
        body = source.split(f'const unsigned char {name}[] = {{', 1)[1].split('};', 1)[0]
        data = bytes(int(v) for v in re.findall(r'\d+', body))
        have |= set(TTFont(io.BytesIO(data)).getBestCmap())
    have |= {0x2794, 0x21c6, 0x21d4, 0x2b06}   # drawn as shapes
    missing = {}
    for f in [DATA / f'{c}.cards' for c in collections] or sorted(DATA.glob('*.cards')):
        for side, lines in parse(f):
            for line in lines:
                m = re.match(r'(?:(?:id|title|f|n|edge):\s?|legend: (?:graphic )?\w+ \d+ \d+ \d+ )(.*)$', line)
                if m:
                    for ch in re.sub(r'\\(bar|vec|hat|box)|\\\\', '', m.group(1)):
                        if ord(ch) not in have:
                            missing.setdefault(ch, []).append(f'{f.stem}/{side}')
    for ch, where in sorted(missing.items()):
        print(f'U+{ord(ch):04X} {ch}: {", ".join(where[:5])}')
    return 1 if missing else 0


def _one(job):
    path, check = job
    WRONG_CODES.clear()
    try:
        return rewrite(path, check=check), None, list(WRONG_CODES)
    except MissingManual as missing:
        return False, str(missing), []


def main(argv):
    import os
    renderer = Path(os.environ.get('NP_CARD_VECTOR_RENDERER') or ROOT / 'build/native-small/np-card-vector-render')
    if argv[:1] == ['draft']:
        for c in argv[1:]:
            print(f'{c}: {draft(c)} draft sides added')
        return 0
    if argv[:1] == ['sheets'] and len(argv) >= 3:
        sheets(Path(argv[1]), argv[2], renderer, '--all' in argv)
        return 0
    if argv[:1] == ['glyphs']:
        return glyphs(argv[1:])
    if argv[:1] == ['codes']:
        return codes()
    if argv and argv[0] == 'gallery':
        gallery(Path(argv[1]), Path(argv[2]) if len(argv) > 2 else ROOT / 'build/native-small/np-card-vector-render')
        return 0
    if not argv or argv[0] not in ('measure', 'check'):
        sys.exit(__doc__)
    files = [DATA / f'{c}.cards' for c in argv[1:]] or sorted(DATA.glob('*.cards'))
    bad, skipped = [], []
    # Collections are independent: up to four at a time (each renders its pages).
    import concurrent.futures
    import os
    with concurrent.futures.ProcessPoolExecutor(max_workers=max(1, min(4, os.cpu_count() or 1))) as pool:
        results = list(pool.map(_one, [(f, argv[0] == 'check') for f in files]))
    for f, (ok, missing, wrong) in zip(files, results):
        for w in wrong:
            print('WRONG CODE ' + w)
        bad += [f.name] if wrong else []
        if missing:
            # Its scans cannot be measured here; say so (the gate fetches the manuals).
            print(f'SKIP {f.name}: manual {missing} is not in this tree (tools/fetch_pac_manuals.py)')
            skipped.append(f.name)
            continue
        if not wrong:
            print(('measured ' if argv[0] == 'measure' else 'current ' if ok else 'STALE ') + f.name)
        bad += [] if ok else [f.name]
    if bad:
        return 1
    return 77 if skipped and len(skipped) == len(files) else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
