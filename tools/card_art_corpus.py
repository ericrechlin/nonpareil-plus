#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Card-scan reference corpus: find printed card images in the pinned pac manuals,
deskew and crop them, and write the .art.xml/.art-anchors.xml sidecars and
pacs/card-art/inventory.json that tools/card_vector.py measures the drawn cards
against, and that tools/card_names.py reads the printed IDs from. The scans are
not packaged or shown by any app (the drawn cards replace
them); this is measuring data only, and the materialize/package/sheets steps went.

No card/program bytes are generated or changed. Scan bytes stay out of git: the
committed sidecars carry page/scale/deskew/crop/inversion and SHA-256 provenance.

Pipeline (each step deterministic for a pinned manual and pdftoppm version):
  scan        find card-shaped images on every page (low-resolution detection)
  extract     per detected card: render at a fixed scale, refine the box, measure
              the skew from the card's long edges, rotate the page, crop, read the
              printed ID (tesseract, a second reader only) and segment the label ink
              into title strip and per-key regions
  inventory   join extracted cards to shipped catalog sides by printed ID
  generate    write sidecars for every matched shipped side

Coordinates are pixel edges; boxes are half-open (x, y, w, h).
"""
import argparse
import hashlib
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

try:                                   # extraction/rendering only; the offline
    import numpy as np                 # corpus checks need neither
    from PIL import Image, ImageOps
except ImportError:
    np = Image = ImageOps = None

ROOT = Path(__file__).resolve().parents[1]
CORPUS = ROOT / 'pacs/card-art'
DETECT_SCALE = 1400
TARGET_CARD_WIDTH = 860          # rendered card width the extract scale aims for

# Card-image families. HP-65 manuals draw the card as a black outline with black
# ink (inverted to the real white-on-black card); HP-67/97 manuals print a filled
# color image of the card. Aspect = width/height of the detected card box.
FAMILIES = {
    'hp65': dict(kind='outline', aspect=(5.6, 6.3), invert=True),
    'hp67': dict(kind='filled', aspect=(5.8, 7.0), invert=False),
}


def family_of(manual):
    return 'hp65' if Path(manual).name.startswith('65-') else 'hp67'


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def renderer_version():
    return subprocess.run(['pdftoppm', '-v'], capture_output=True, text=True).stderr.splitlines()[0]


def page_count(pdf):
    out = subprocess.run(['pdfinfo', str(pdf)], capture_output=True, text=True, check=True).stdout
    return int(re.search(r'^Pages:\s+(\d+)', out, re.M).group(1))


def render(pdf, page, scale, gray=False):
    """One page rendered with pdftoppm -scale-to (long edge), as PNG bytes."""
    with tempfile.TemporaryDirectory(prefix='np-card-art-') as d:
        cmd = ['pdftoppm', '-f', str(page), '-l', str(page), '-scale-to', str(scale), '-singlefile', '-png']
        if gray:
            cmd.append('-gray')
        subprocess.run(cmd + [str(pdf), d + '/p'], check=True, timeout=120)
        return (Path(d) / 'p.png').read_bytes()


def load(png):
    import io
    return Image.open(io.BytesIO(png))


# ---------------------------------------------------------------- detection

def dilate(b, dx, dy):
    o = b.copy()
    for s in range(1, dx + 1):
        o[:, s:] |= b[:, :-s]
        o[:, :-s] |= b[:, s:]
    p = o.copy()
    for s in range(1, dy + 1):
        o[s:] |= p[:-s]
        o[:-s] |= p[s:]
    return o


def runs(row):
    r = np.concatenate([[0], row.astype(np.int8), [0]])
    d = np.diff(r)
    return list(zip(np.where(d == 1)[0].tolist(), np.where(d == -1)[0].tolist()))


def detect(gray, family):
    """Card boxes on one grayscale page: pairs of long horizontal edges (or one
    thick filled band) with a card aspect, confirmed by side edges or fill."""
    spec = FAMILIES[family]
    H, W = gray.shape
    dark = gray < 128
    if spec['kind'] == 'filled':
        # Close the bright label text inside a filled card so its rows stay one
        # band: dilate the dark mask, then erode it back (erode = not dilate(not)).
        dark = ~dilate(~dilate(dark, 8, 4), 8, 4)
    dd = dilate(dark, 2, 1)
    minw = int(W * 0.28)
    lines = []
    for y in range(H):
        for a, b in runs(dd[y]):
            if b - a < minw:
                continue
            for L in lines:
                if y - L['y1'] <= 2 and min(b, L['x1']) - max(a, L['x0']) > 0.8 * min(b - a, L['x1'] - L['x0']):
                    L.update(y1=y, x0=min(L['x0'], a), x1=max(L['x1'], b))
                    break
            else:
                lines.append(dict(y0=y, y1=y, x0=a, x1=b))
    lo, hi = spec['aspect']
    cands = []
    for L in lines:
        x0, x1, y0, y1 = L['x0'], L['x1'], L['y0'], L['y1']
        w = x1 - x0
        th = y1 - y0 + 1
        if spec['kind'] == 'filled' and th > w / hi and lo <= w / th <= hi and dark[y0:y1 + 1, x0:x1].mean() > 0.5:
            cands.append([x0, y0, w, th])
            continue
        if spec['kind'] != 'outline':
            continue
        for M in lines:
            if M is L or M['y0'] <= y1:
                continue
            h = M['y1'] - y0 + 1
            X0, X1 = min(x0, M['x0']), max(x1, M['x1'])
            # The cut corner shortens one long edge; the card width is their union.
            if not lo <= (X1 - X0) / h <= hi:
                continue
            if abs(M['x1'] - x1) > 0.06 * (X1 - X0) or min(x1, M['x1']) - max(x0, M['x0']) < 0.7 * (X1 - X0):
                continue
            box = dark[y0:M['y1'] + 1, X0:X1]
            m = max(4, w // 40)
            cov = dark[y0:M['y1'] + 1, max(0, X0 - m):X1 + m].mean(0)
            if box.mean() < 0.5 and cov[:2 * m].max() > 0.38 and cov[-2 * m:].max() > 0.6:
                cands.append([X0, y0, X1 - X0, h])
    out = []
    for c in sorted(cands, key=lambda c: -c[2] * c[3]):
        x, y, w, h = c
        if any(o[0] - 4 <= x and o[1] - 4 <= y and x + w <= o[0] + o[2] + 4 and y + h <= o[1] + o[3] + 4 for o in out):
            continue
        out.append(c)
    return sorted(out, key=lambda c: (c[1], c[0]))


def scan(pdf):
    family = family_of(pdf)
    found = {}
    with tempfile.TemporaryDirectory(prefix='np-card-art-') as d:
        subprocess.run(['pdftoppm', '-scale-to', str(DETECT_SCALE), '-gray', '-png', str(pdf), d + '/p'],
                       check=True, timeout=3600)
        for f in sorted(Path(d).glob('p-*.png'), key=lambda f: int(f.stem.split('-')[1])):
            boxes = detect(np.asarray(Image.open(f).convert('L')), family)
            if boxes:
                found[int(f.stem.split('-')[1])] = boxes
    return found


# ---------------------------------------------------------------- components

def components(mask):
    """8-connected components of a boolean mask: list of (x0, y0, x1, y1, area)
    with half-open bounds. Run-based union-find; masks here are card crops."""
    parent = []

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    prev = []
    allruns = []
    for y in range(mask.shape[0]):
        cur = []
        for a, b in runs(mask[y]):
            idx = len(parent)
            parent.append(idx)
            for pa, pb, pi in prev:
                if pa <= b and pb >= a:        # 8-connected overlap (b, pb exclusive)
                    ra, rb = find(idx), find(pi)
                    if ra != rb:
                        parent[max(ra, rb)] = min(ra, rb)
            cur.append((a, b, idx))
            allruns.append((y, a, b, idx))
        prev = cur
    boxes = {}
    for y, a, b, idx in allruns:
        r = find(idx)
        x0, y0, x1, y1, n = boxes.get(r, (a, y, b, y + 1, 0))
        boxes[r] = (min(x0, a), min(y0, y), max(x1, b), max(y1, y + 1), n + b - a)
    return sorted(boxes.values(), key=lambda c: (c[0], c[1]))


# ---------------------------------------------------------------- one card

def extract_scale(detect_width):
    return int(min(4000, max(1400, round(DETECT_SCALE * TARGET_CARD_WIDTH / detect_width / 100) * 100)))


def edge_profile(dark, top):
    """Per column (middle 80%), the y of the first dark row from the top
    (top=True) or the last from the bottom; None where absent."""
    h, w = dark.shape
    xs, ys = [], []
    for x in range(int(w * 0.1), int(w * 0.9)):
        col = dark[:, x]
        idx = np.flatnonzero(col)
        if not len(idx):
            continue
        xs.append(x)
        ys.append(idx[0] if top else idx[-1])
    return np.array(xs, float), np.array(ys, float)


def robust_slope(xs, ys):
    keep = np.ones(len(xs), bool)
    for _ in range(4):
        if keep.sum() < 20:
            return None
        k, c = np.polyfit(xs[keep], ys[keep], 1)
        res = np.abs(ys - (k * xs + c))
        keep = res <= max(1.5, np.percentile(res[keep], 70))
    return float(k)


def measure_skew(gray, box, family):
    """Skew in degrees (positive = card rotated clockwise on the page) from the
    card's long edges inside a slightly enlarged box."""
    x, y, w, h = box
    m = max(6, h // 6)
    sub = gray[max(0, y - m):y + h + m, x:x + w] < 128
    slopes = []
    for top in (True, False):
        if family == 'hp67' and top:
            continue          # the filled card's top edge carries the code squares
        xs, ys = edge_profile(sub, top)
        s = robust_slope(xs, ys) if len(xs) else None
        if s is not None:
            slopes.append(s)
    if not slopes:
        return 0.0
    return float(np.degrees(np.arctan(np.median(slopes))))


def refine(gray, approx, family):
    """Exact card bounds near an approximate box (pixel edges, half-open)."""
    x, y, w, h = approx
    for m in (max(8, h // 8), max(4, h // 16)):
        X0, Y0 = max(0, x - m), max(0, y - m)
        sub = gray[Y0:y + h + m, X0:x + w + m] < 128
        boxes = detect_card_in(sub, family)
        if not boxes:
            continue
        bx, by, bw, bh = max(boxes, key=lambda b: b[2] * b[3])
        if abs(bh - h) <= 0.12 * h and abs(bw - w) <= 0.08 * w:
            return [X0 + bx, Y0 + by, bw, bh]
    return None


def detect_card_in(dark, family):
    rows = dark.mean(1)
    cols = dark.mean(0)
    if family == 'hp67':
        ys = np.flatnonzero(rows > 0.45)
        xs = np.flatnonzero(cols > 0.45)
    else:
        ys = np.flatnonzero(rows > 0.4)          # the two long outline edges
        xs = np.flatnonzero(cols > 0.25)         # the side edges (the cut corner halves one)
    if len(ys) < 2 or len(xs) < 2:
        return []
    return [[int(xs[0]), int(ys[0]), int(xs[-1] - xs[0] + 1), int(ys[-1] - ys[0] + 1)]]


def card_image(pdf, page, detect_box, family):
    """Render, deskew and crop one detected card. Returns the provenance record
    and the (uninverted) RGB crop, or raises ValueError with the reason."""
    scale = extract_scale(detect_box[2])
    png = render(pdf, page, scale)
    im = load(png).convert('RGB')
    f = im.height / DETECT_SCALE if im.height >= im.width else im.width / DETECT_SCALE
    approx = [int(round(v * f)) for v in detect_box]
    gray = np.asarray(im.convert('L'))
    box = refine(gray, approx, family)
    if not box:
        raise ValueError('card edges not found at extract scale')
    angle = measure_skew(gray, box, family)
    milli = int(round(angle * 1000))
    # Rotate only when the skew moves an edge by at least one pixel across the card.
    if abs(np.tan(np.radians(milli / 1000)) * box[2]) < 1.0:
        milli = 0
    if milli:
        im = im.rotate(milli / 1000, resample=Image.BICUBIC, fillcolor=(255, 255, 255))
        gray = np.asarray(im.convert('L'))
        box = refine(gray, box, family)
        if not box:
            raise ValueError('card edges lost after deskew')
    x, y, w, h = box
    if w > 2048 or h > 512:
        raise ValueError('card crop exceeds the artwork bitmap limit')
    crop = im.crop((x, y, x + w, y + h))
    return dict(page=page, scale=scale, deskew_millidegrees=milli, crop=[x, y, w, h],
                page_sha256=sha256(png)), crop, png


# ---------------------------------------------------------------- ink

def ink_mask(crop, family):
    a = np.asarray(crop.convert('RGB')).astype(int)
    lum = a.mean(2)
    if family == 'hp65':
        return lum < 128
    return (lum > 95) | ((a[..., 0] - a[..., 2]) > 45)     # white or gold ink on the black card


def words(crop, family):
    """Glyph components (minus anything touching the crop edge: outline, page
    background, code squares) merged into words. Each word: dict(box, color)."""
    mask = ink_mask(crop, family)
    h, w = mask.shape
    comps = [c for c in components(mask)
             if c[0] > 0 and c[1] > 0 and c[2] < w and c[3] < h and c[4] >= 3]
    if not comps:
        return []
    heights = sorted(c[3] - c[1] for c in comps if c[3] - c[1] > 3)
    em = heights[len(heights) // 2] if heights else 10
    out = []
    for x0, y0, x1, y1, n in sorted(comps):
        for word in out:
            X0, Y0, X1, Y1 = word['box']
            overlap = min(y1, Y1) - max(y0, Y0)
            # Same line only (stacked label/title lines stay separate words); a
            # subscript or superscript still overlaps its base by a third.
            if overlap > 0.33 * min(y1 - y0, Y1 - Y0) and x0 - X1 <= 0.45 * em and x1 > X0 - 0.45 * em:
                word['box'] = [min(X0, x0), min(Y0, y0), max(X1, x1), max(Y1, y1)]
                word['n'] += n
                break
        else:
            out.append(dict(box=[x0, y0, x1, y1], n=n))
    # Merge words that ended up overlapping after growth.
    changed = True
    while changed:
        changed = False
        for i in range(len(out)):
            for j in range(i + 1, len(out)):
                a, b = out[i]['box'], out[j]['box']
                if min(a[2], b[2]) - max(a[0], b[0]) > 0 and min(a[3], b[3]) - max(a[1], b[1]) > 0:
                    out[i]['box'] = [min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3])]
                    out[i]['n'] += out[j]['n']
                    del out[j]
                    changed = True
                    break
            if changed:
                break
    rgb = np.asarray(crop.convert('RGB')).astype(int)
    for word in out:
        x0, y0, x1, y1 = word['box']
        sel = mask[y0:y1, x0:x1]
        px = rgb[y0:y1, x0:x1][sel]
        word['gold'] = bool(family == 'hp67' and len(px) and (px[:, 0] - px[:, 2]).mean() > 40)
        word['em'] = em
    return sorted(out, key=lambda d: (d['box'][1], d['box'][0]))


def work_dir(manual):
    return ROOT / 'build/card-art/work' / Path(manual).stem


def extract_manual(manual, pages=None):
    """Detect and crop every card image of one manual into build/card-art/work."""
    manual = Path(manual).resolve()
    family = family_of(manual)
    out = work_dir(manual)
    out.mkdir(parents=True, exist_ok=True)
    found = scan(manual)
    cards, failures = [], []
    for page, boxes in sorted(found.items()):
        if pages and page not in pages:
            continue
        for index, box in enumerate(boxes):
            name = f'p{page:03}-{index}'
            try:
                rec, crop, _ = card_image(manual, page, box, family)
            except ValueError as error:
                failures.append(dict(name=name, page=page, detect_box=box, reason=str(error)))
                continue
            crop.save(out / (name + '.png'))
            rec.update(name=name, detect_box=box, words=words(crop, family))
            cards.append(rec)
    result = dict(manual=str(manual.relative_to(ROOT)), manual_sha256=sha256(manual.read_bytes()),
                  family=family, renderer=renderer_version(), cards=cards, failures=failures)
    (out / 'cards.json').write_text(json.dumps(result, indent=1))
    return result


# ---------------------------------------------------------------- layout

def center(b):
    return (b[0] + b[2]) / 2, (b[1] + b[3]) / 2


def find_id(ws, w, h):
    """The printed card ID: the tallest wide word in the upper right (gold on
    HP-67/97 cards), plus the words of its run on the same line."""
    cands = [d for d in ws if d['box'][1] < 0.45 * h and center(d['box'])[0] > 0.5 * w
             and (d['box'][2] - d['box'][0]) >= 0.6 * (d['box'][3] - d['box'][1])]
    if any(d['gold'] for d in cands):
        cands = [d for d in cands if d['gold']]
    if not cands:
        return []
    tall = max(cands, key=lambda d: d['box'][3] - d['box'][1])
    ty0, ty1 = tall['box'][1], tall['box'][3]
    line = [d for d in cands if min(d['box'][3], ty1) - max(d['box'][1], ty0) > 0.5 * (ty1 - ty0)
            and abs((d['box'][3] - d['box'][1]) - (ty1 - ty0)) <= 0.25 * (ty1 - ty0)]
    line.sort(key=lambda d: d['box'][0])
    # Keep the contiguous run that contains the tallest word.
    i = line.index(tall)
    lo = hi = i
    gap = 1.2 * (ty1 - ty0)
    while lo > 0 and line[lo]['box'][0] - line[lo - 1]['box'][2] <= gap:
        lo -= 1
    while hi + 1 < len(line) and line[hi + 1]['box'][0] - line[hi]['box'][2] <= gap:
        hi += 1
    run = line[lo:hi + 1]
    # A card digit printed apart ('07A 1') is narrow, so not a candidate above.
    for d in sorted(ws, key=lambda d: d['box'][0]):
        b = d['box']
        if (d not in run and b[0] >= run[-1]['box'][2] and b[0] - run[-1]['box'][2] <= gap
                and min(b[3], ty1) - max(b[1], ty0) > 0.5 * (ty1 - ty0)):
            run.append(d)
    return run


def split_rows(ws, w, h, family):
    """(title words, ID words, label words, code-square/edge furniture) of one card."""
    # Notches (HP-67 top edge), logo and side tag (outer 7% at either end).
    furniture = [d for d in ws if (family == 'hp67' and d['box'][3] <= 0.16 * h)
                 or not 0.07 * w < center(d['box'])[0] < 0.93 * w]
    rest = [d for d in ws if d not in furniture]
    ident = find_id(rest, w, h)
    if not ident:
        return None
    id_top = min(d['box'][1] for d in ident)
    id_bottom = max(d['box'][3] for d in ident)
    id_h = id_bottom - id_top
    id_left = min(d['box'][0] for d in ident)
    others = [d for d in rest if d not in ident]
    # Title line 1: words left of the ID starting within its upper third.
    title = [d for d in others if d['box'][1] < id_top + 0.3 * id_h and d['box'][2] <= id_left + 4]
    labels = [d for d in others if d not in title and d['box'][1] >= id_bottom - 0.15 * id_h]
    beside = [d for d in others if d not in title and d not in labels]
    if title:
        t0, t1 = min(d['box'][0] for d in title), max(d['box'][2] for d in title)
        tc = (t0 + t1) / 2
        # Ink beside the ID below title line 1: a title continuation is a wide
        # phrase centered under line 1 ('AND BEARING TRAVERSES', '(SPECIAL
        # CASE)'); anything else is the first line of a key label (HP-65 labels
        # can start level with the tall ID: 'Rs1' over 'Rp2').
        for p in phrases(beside):
            b = p['box']
            continuation = abs((b[0] + b[2]) / 2 - tc) < 0.08 * w and (b[2] - b[0]) > 0.25 * (t1 - t0)
            target = title if continuation else labels
            target.extend(d for d in beside if d['box'] in p['parts'])
    else:
        title = beside
    return title, ident, labels, furniture


def fit_columns(xs):
    """Five equally spaced key columns (normalized offset of A and pitch) that
    best explain the label-word centers xs (normalized to the card width)."""
    xs = np.asarray(xs)
    best = None
    # Physical range of every card family seen: key A centered at 9-19% of
    # the card width, pitch 15-20% (five keys under the label window).
    for pitch in np.arange(0.150, 0.200, 0.0005):
        for off in np.arange(0.090, 0.190, 0.001):
            cols = off + pitch * np.arange(5)
            d = np.abs(xs[:, None] - cols[None]).min(1)
            # Fixed tolerance in card widths: a pitch-relative window would
            # favour larger pitches.
            near = d <= 0.03
            score = near.sum() - d[near].sum() / 0.03
            if best is None or score > best[0]:
                best = (score, float(off), float(pitch))
    return round(best[1], 4), round(best[2], 4)


def phrases(ws):
    """Words of one label line joined across word spaces (< 0.8 em), per ink
    color; the unit that is assigned to a key."""
    out = []
    for d in sorted(ws, key=lambda d: d['box'][0]):
        b = d['box']
        for p in out:
            P = p['box']
            hmin = min(b[3] - b[1], P[3] - P[1])
            if (p['gold'] == d['gold'] and min(b[3], P[3]) - max(b[1], P[1]) >= 0.5 * hmin
                    and b[0] - P[2] <= 0.8 * d['em']):
                p['box'] = [min(P[0], b[0]), min(P[1], b[1]), max(P[2], b[2]), max(P[3], b[3])]
                p['parts'].append(b)
                break
        else:
            out.append(dict(box=list(b), parts=[b], gold=d['gold']))
    return out


def join_marks(lines):
    """Fold a line much shorter than the region's tallest (an overbar, dot or
    accent printed apart: the bar of x-bar is 2 px) into its vertical
    neighbour; it is part of that glyph line, not a line of its own."""
    lines = [list(b) for b in lines]
    while len(lines) > 1:
        tallest = max(b[3] for b in lines)
        small = [i for i, b in enumerate(lines) if b[3] < 0.35 * tallest]
        if not small:
            break
        i = small[0]
        j = min((k for k in range(len(lines)) if k != i),
                key=lambda k: abs((lines[k][1] + lines[k][3] / 2) - (lines[i][1] + lines[i][3] / 2)))
        a, b = lines[i], lines[j]
        x0, y0 = min(a[0], b[0]), min(a[1], b[1])
        lines[j] = [x0, y0, max(a[0] + a[2], b[0] + b[2]) - x0, max(a[1] + a[3], b[1] + b[3]) - y0]
        del lines[i]
    return lines


def line_boxes(mask, box):
    """Ink lines inside one region box: runs of inked rows separated by at least
    two blank rows; each with its own horizontal ink extent."""
    x0, y0, x1, y1 = box
    sub = mask[y0:y1, x0:x1]
    rows = sub.any(1)
    out = []
    y = 0
    while y < len(rows):
        if not rows[y]:
            y += 1
            continue
        start = y
        while y < len(rows) and (rows[y] or (y + 1 < len(rows) and rows[y + 1])):   # 1 blank row stays inside
            y += 1
        cols = np.flatnonzero(sub[start:y].any(0))
        out.append([x0 + int(cols[0]), y0 + start, int(cols[-1] - cols[0] + 1), y - start])
    return out


def tail_glyphs(crop, family, ident):
    """Glyphs printed after the ID's last hyphen (program digits, card letter
    and an optional card digit), counted from the ink; None without a hyphen."""
    x0 = min(d['box'][0] for d in ident)
    y0 = min(d['box'][1] for d in ident)
    x1 = max(d['box'][2] for d in ident)
    y1 = max(d['box'][3] for d in ident)
    mask = ink_mask(crop.crop((x0, y0, x1, y1)), family)
    H = y1 - y0
    glyphs = []
    for c in components(mask):
        if c[4] < 4:
            continue
        for g in glyphs:   # merge pieces of one glyph (mostly inside it in x); kerned pairs stay apart
            if min(g[2], c[2]) - max(g[0], c[0]) > 0.6 * min(g[2] - g[0], c[2] - c[0]):
                g[0], g[1], g[2], g[3] = min(g[0], c[0]), min(g[1], c[1]), max(g[2], c[2]), max(g[3], c[3])
                break
        else:
            glyphs.append(list(c[:4]))
    glyphs.sort()
    hyphens = [i for i, g in enumerate(glyphs) if g[3] - g[1] < 0.45 * H and g[2] - g[0] >= 0.8 * (g[3] - g[1])]
    if not hyphens:
        return None
    return len(glyphs) - hyphens[-1] - 1


def ocr_box(crop, family, box, whitelist=None, psm='7'):
    """Tesseract reading (second reader only) of one box: ink as black on
    white, 3x, single line. Returns the raw string."""
    x0, y0, x1, y1 = box
    mask = ink_mask(crop.crop((x0, y0, x1, y1)), family)
    img = Image.fromarray(np.where(mask, 0, 255).astype(np.uint8)).resize(((x1 - x0) * 3, (y1 - y0) * 3), Image.LANCZOS)
    img = ImageOps.expand(img, 20, 255)
    with tempfile.TemporaryDirectory(prefix='np-card-art-') as d:
        img.save(d + '/id.png')
        extra = ['-c', 'tessedit_char_whitelist=' + whitelist] if whitelist else []
        out = subprocess.run(['tesseract', d + '/id.png', '-', '--psm', psm] + extra,
                             capture_output=True, text=True).stdout
    return ' '.join(out.split())


def read_id(card, crop, family, ident, w, h, manual):
    """OCR readings of the printed ID; sets card['printed'] (or None)."""
    ix0 = min(d['box'][0] for d in ident)
    iy0, iy1 = min(d['box'][1] for d in ident), max(d['box'][3] for d in ident)
    ix1 = max(d['box'][2] for d in ident)
    # Four readings: the ID words alone, and the ID's line from 25% of the card
    # leftwards (catches a prefix printed with a wide gap, 'AV 1 -14A'), each
    # with line and raw-line segmentation. A strict majority decides.
    alnum = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789- '
    short = Path(manual).stem == '65-stress'
    boxes = [[max(0, ix0 - 4), max(0, iy0 - 3), min(w, ix1 + 6), min(h, iy1 + 3)],
             [max(0, int(ix0 - 0.25 * w)), max(0, iy0 - 3), min(w, ix1 + 6), min(h, iy1 + 3)]]
    readings = [ocr_box(crop, family, b, alnum, psm) for b in boxes for psm in ('7', '13')]
    import collections
    votes = collections.Counter(tuple(p) for p in (parse_printed(r, short) for r in readings) if p)
    ranked = votes.most_common()
    card['id_readings'] = readings
    card['id_ocr'] = readings[1]
    # Strict majority: at least two readings agree and no other parse ties.
    ok = ranked and ranked[0][1] >= 2 and (len(ranked) == 1 or ranked[1][1] < ranked[0][1])
    card['printed'] = list(ranked[0][0]) if ok else None
    tail = tail_glyphs(crop, family, ident)
    card['id_tail_glyphs'] = tail
    # Only the observed OCR artifact is corrected: a trailing '4' after the
    # letter (A read twice) when the ink shows no glyph after the letter.
    # Touching bold glyphs undercount, so the count never adds or removes
    # anything else.
    if card['printed'] and tail is not None and card['printed'][2] == 4:
        prog_digits = len(str(card['printed'][0])) if short else 2
        if tail == prog_digits + 1:
            card['printed'][2] = 0
    card['id_votes'] = {'-'.join(map(str, k)): v for k, v in ranked}


def analyse_manual(manual):
    """Layout every extracted card of one manual: rows, columns, regions."""
    work = work_dir(manual)
    data = json.loads((work / 'cards.json').read_text())
    family = data['family']
    parsed = []
    xs = []
    for card in data['cards']:
        w, h = card['crop'][2], card['crop'][3]
        card['words'] = words(Image.open(work / (card['name'] + '.png')).convert('RGB'), family)
        rows = split_rows(card['words'], w, h, family)
        card['problems'] = []
        if rows is None:
            card['problems'].append('no printed ID found')
            continue
        parsed.append((card, rows))
        crop = Image.open(work / (card['name'] + '.png')).convert('RGB')
        read_id(card, crop, family, rows[1], w, h, manual)
    # Key columns from real cards only (a readable printed ID): table pages
    # detected as card-shaped would skew the fit (Medical, Surveying).
    real = [(card, rows) for card, rows in parsed if card.get('printed')] or parsed
    for card, rows in real:
        w = card['crop'][2]
        xs += [center(p['box'])[0] / w for p in phrases(rows[2])]
    if not parsed:
        data['columns'] = None
        return data
    off, pitch = fit_columns(xs)
    data['columns'] = dict(offset=off, pitch=pitch)
    centers = off + pitch * np.arange(5)
    for card, (title, ident, labels, furniture) in parsed:
        w, h = card['crop'][2], card['crop'][3]
        crop = Image.open(work / (card['name'] + '.png')).convert('RGB')
        mask = ink_mask(crop, family)
        if title:
            tb = [min(d['box'][0] for d in title) - 3, min(d['box'][1] for d in title) - 3,
                  max(d['box'][2] for d in title) + 3, max(d['box'][3] for d in title) + 3]
            card['title_ocr'] = ocr_box(crop, family, [max(0, tb[0]), max(0, tb[1]), min(w, tb[2]), min(h, tb[3])], psm='6')
        id_h = max(d['box'][3] for d in ident) - min(d['box'][1] for d in ident)
        id_b = max(d['box'][3] for d in ident)
        if id_h > 0.32 * h:
            card['problems'].append(f'printed ID not located (candidate {id_h}px tall on a {h}px card)')
        # Labels hung from markers on the title line (ChmE1-05A, SA1-10A) read as
        # title; a card without any key label must have no ink below its title.
        low_title = [d['box'] for d in title if d['box'][3] > id_b + 0.35 * id_h]
        tb = [d['box'] for d in title + ident]
        card['title_strip'] = [max(0, min(b[0] for b in tb) - 2), max(0, min(b[1] for b in tb) - 2)]
        card['title_strip'] += [min(w, max(b[2] for b in tb) + 2) - card['title_strip'][0],
                                min(h, max(b[3] for b in tb) + 2) - card['title_strip'][1]]
        card['id_box'] = [min(d['box'][0] for d in ident), min(d['box'][1] for d in ident),
                          max(d['box'][2] for d in ident), max(d['box'][3] for d in ident)]
        regions = {}
        excluded = []
        lo, hi = (off - 0.6 * pitch) * w, (off + 4.6 * pitch) * w
        inside = []
        for d in labels:
            if lo <= center(d['box'])[0] <= hi:
                inside.append(d)
            else:
                excluded.append(d['box'])          # logo, side tag: card furniture
                cx = center(d['box'])[0] / w
                if d['n'] >= 15 and 0.07 < cx < 0.93:     # logo/side tag sit at the card ends
                    card['problems'].append(f'ink {d["box"]} outside the five key columns')
        for phrase in phrases(inside):
            b = phrase['box']
            cx = center(b)[0]
            k = int(np.argmin(np.abs(centers * w - cx)))
            dist = abs(centers[k] * w - cx) / (pitch * w)
            key = "ABCDE"[k]
            tiny = max(b[2] - b[0], b[3] - b[1]) < 0.7 * labels[0]['em']   # '*' markers beside a label
            if (b[2] - b[0]) > 1.15 * pitch * w:
                card['problems'].append(f'label {b} spans more than one key')
            # Off-centre is judged on the whole label of a key (below): a word of
            # a letter-spaced label ('PTNT  #') alone can sit off centre.
            row = 'shifted' if phrase['gold'] else 'normal'
            regions.setdefault((row, k), []).extend(phrase['parts'])
        for (row, k), boxes in regions.items():
            ux = (min(b[0] for b in boxes) + max(b[2] for b in boxes)) / 2
            dist = abs(centers[k] * w - ux) / (pitch * w)
            if dist > 0.3:
                card['problems'].append(f'{row} label of key {"ABCDE"[k]} is {dist:.2f} pitch off its key')
        card['excluded'] = excluded + [d['box'] for d in furniture]
        card['regions'] = []
        for (row, k), boxes in sorted(regions.items()):
            bx = [min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes)]
            region_mask = np.zeros_like(mask)
            for b in boxes:
                region_mask[b[1]:b[3], b[0]:b[2]] = mask[b[1]:b[3], b[0]:b[2]]
            ink = join_marks(line_boxes(region_mask, bx))
            card['regions'].append(dict(row=row, key='ABCDE'[k], ink=ink, words=boxes,
                                        anchor_x2=bx[0] + bx[2]))
            if len(ink) > 4:
                card['problems'].append(f'{row} {"ABCDE"[k]} has {len(ink)} ink lines')
        # Crops: ink union + 2 px, shrunk when neighbors would overlap.
        for r in card['regions']:
            u = [min(b[0] for b in r['ink']), min(b[1] for b in r['ink']),
                 max(b[0] + b[2] for b in r['ink']), max(b[1] + b[3] for b in r['ink'])]
            r['ink_union'] = u
        for r in card['regions']:
            for margin in (2, 1, 0):
                u = r['ink_union']
                c = [max(0, u[0] - margin), max(0, u[1] - margin), min(w, u[2] + margin), min(h, u[3] + margin)]
                if not any(o is not r and min(c[2], o['ink_union'][2] + 2) > max(c[0], o['ink_union'][0] - 2)
                           and min(c[3], o['ink_union'][3] + 2) > max(c[1], o['ink_union'][1] - 2)
                           for o in card['regions']) or margin == 0:
                    break
            r['crop'] = [c[0], c[1], c[2] - c[0], c[3] - c[1]]
        for i, r in enumerate(card['regions']):
            for o in card['regions'][:i]:
                a, b = r['crop'], o['crop']
                if min(a[0] + a[2], b[0] + b[2]) > max(a[0], b[0]) and min(a[1] + a[3], b[1] + b[3]) > max(a[1], b[1]):
                    card['problems'].append(f'regions {r["row"]} {r["key"]} and {o["row"]} {o["key"]} overlap')
        if not card['regions'] and low_title:
            card['problems'].append(f'no key labels found, but ink {low_title[0]} lies below the title line')
        rows_present = {r['row'] for r in card['regions']}
        if family == 'hp65' and rows_present - {'normal'}:
            card['problems'].append('gold ink on an HP-65 card')
    hand = SECOND_SOURCES.get(Path(manual).stem, {}).get('cards', {})
    for name, given in hand.items():
        base = next(c for c in data['cards'] if c['name'] == name)
        x, y, w, h = given['crop']
        dx, dy = x - base['crop'][0], y - base['crop'][1]
        full = Image.open(work / (name + '.png')).convert('RGB')
        assert dx >= 0 and dy >= 0 and dx + w <= full.width and dy + h <= full.height, (name, given['crop'], base['crop'])
        crop = full.crop((dx, dy, dx + w, dy + h))
        base.update(crop=list(given['crop']), printed=list(given['printed']), printed_by='the photograph (second source)',
                    layout_by='SECOND_SOURCES (given boxes; ink measured on the scan)')
        variants = sorted({r for (n, r) in [v for v in SECOND_SOURCES[Path(manual).stem]['sides'].values()] if n == name})
        for rotate in variants:
            card = base if not rotate else dict(base, name=f'{name}-r{rotate}', rotate=rotate)
            img = crop.transpose(Image.Transpose.ROTATE_180) if rotate else crop
            img.save(work / (card['name'] + '.png'))
            hand_layout(card, img, family, given, rotate)
            if rotate:
                data['cards'].append(card)
    (work / 'layout.json').write_text(json.dumps(data, indent=1))
    return data


def overlay(manual, out_png, names=None):
    """Review sheet: each card crop with title strip, ID, regions and ink lines."""
    from PIL import ImageDraw
    work = work_dir(manual)
    data = json.loads((work / 'layout.json').read_text())
    tiles = []
    for card in data['cards']:
        if names and card['name'] not in names:
            continue
        im = Image.open(work / (card['name'] + '.png')).convert('RGB')
        d = ImageDraw.Draw(im)
        if 'regions' in card:
            t = card['title_strip']
            d.rectangle([t[0], t[1], t[0] + t[2] - 1, t[1] + t[3] - 1], outline=(0, 160, 255), width=2)
            for r in card['regions']:
                c = r['crop']
                col = (255, 0, 0) if r['row'] == 'normal' else (0, 200, 0)
                d.rectangle([c[0], c[1], c[0] + c[2] - 1, c[1] + c[3] - 1], outline=col, width=2)
                d.text((c[0] + 2, c[1] + c[3] + 1), r['key'], fill=col)
                ax = r['anchor_x2'] / 2
                d.line([ax, c[1] - 4, ax, c[1] + c[3] + 4], fill=col)
            for b in card['excluded']:
                d.rectangle([b[0], b[1], b[2] - 1, b[3] - 1], outline=(255, 0, 255))
        im.thumbnail((620, 140))
        tiles.append((f"{card['name']} id={card.get('id_ocr')!r} {'; '.join(card.get('problems', []))[:80]}", im))
    W = 1260
    rows = [tiles[i:i + 2] for i in range(0, len(tiles), 2)]
    sheet = Image.new('RGB', (W, max(1, len(rows)) * 165), '#777')
    dr = ImageDraw.Draw(sheet)
    for r, row in enumerate(rows):
        for c, (label, t) in enumerate(row):
            sheet.paste(t, (c * 630 + 5, r * 165 + 16))
            dr.text((c * 630 + 5, r * 165 + 2), label, fill='yellow')
    sheet.save(out_png)


# ---------------------------------------------------------------- identity

# Manual of every catalog collection (prefix routes the mixed Greendyk set).
COLLECTION_MANUALS = {
    'cards-hp65-aviation': '65-aviation', 'cards-hp65-chemical': '65-chemical',
    'cards-hp65-ee2': '65-ee2', 'cards-hp65-finance': '65-finance',
    'cards-hp65-ee1': '65-ee1', 'cards-hp65-standard': '65-standard',
    'cards-hp65-machine': '65-machinedesign', 'cards-hp65-math1': '65-math1',
    'cards-hp65-math2': '65-math2', 'cards-hp65-medical': '65-medical',
    'cards-hp65-navigation': '65-navigation', 'cards-hp65-stat1': '65-stat1',
    'cards-hp65-stat2': '65-stat2', 'cards-hp65-stress': '65-stress',
    'cards-hp65-surveying': '65-surveying',
    'cards-hp67-97-business': '67-business', 'cards-hp67-97-clinical': '67-clinical',
    'cards-hp67-97-games': '67-games',
    'cards-hp67-97-math': '67-math', 'cards-hp67-97-navigation': '67-navigation',
    'cards-hp67-97-standard': '67-standard', 'cards-hp67-97-surveying': '67-surveying',
    'cards-hp67-standard': '67-standard', 'cards-hp97-standard': '97-standard',
    'cards-hp67-97-ce1': '67-civil', 'cards-hp67-97-ee1': '67-ee', 'cards-hp67-97-me1': '67-me',
    'cards-hp67-97-stat1': '67-stat',
}
# Second sources: a pinned scan other than a collection's manual, used only for sides no manual pictures, laid out by
# given boxes (hand_layout). None now: SD-12B, which the Internet Archive wallet photograph once supplied, is pictured on
# page 12-01 (PDF 82) of the hp67-pac-standard-en.pdf (pacs/card-art/hand-located.json).
SECOND_SOURCES = {}


def hand_layout(card, crop, family, given, rotate):
    """A second-source card laid out from given boxes (SECOND_SOURCES): per key, the
    ink inside its box, measured as analyse_manual measures every other card."""
    w, h = crop.size
    def turn(b):
        return [w - b[2], h - b[3], w - b[0], h - b[1]] if rotate else list(b)
    mask = ink_mask(crop, family)
    card['problems'] = []
    card['title_strip'] = (lambda b: [b[0], b[1], b[2] - b[0], b[3] - b[1]])(turn(given['title']))
    card['id_box'] = turn(given['ident'])
    card['regions'] = []
    for key, box in sorted(given['labels'][rotate].items()):
        bx = turn(box)
        region_mask = np.zeros_like(mask)
        region_mask[bx[1]:bx[3], bx[0]:bx[2]] = mask[bx[1]:bx[3], bx[0]:bx[2]]
        ink = join_marks(line_boxes(region_mask, bx))
        if not ink:
            card['problems'].append(f'no ink in the given box of key {key}')
            continue
        u = [min(b[0] for b in ink), min(b[1] for b in ink), max(b[0] + b[2] for b in ink), max(b[1] + b[3] for b in ink)]
        card['regions'].append(dict(row='normal', key=key, ink=ink, words=[bx], anchor_x2=bx[0] + bx[2], ink_union=u,
                                    crop=[max(0, u[0] - 1), max(0, u[1] - 1), min(w, u[2] + 1) - max(0, u[0] - 1),
                                          min(h, u[3] + 1) - max(0, u[1] - 1)]))
        if len(ink) > 4:
            card['problems'].append(f'normal {key} has {len(ink)} ink lines')
    for i, r in enumerate(card['regions']):
        for o in card['regions'][:i]:
            a, b = r['crop'], o['crop']
            if min(a[0] + a[2], b[0] + b[2]) > max(a[0], b[0]) and min(a[1] + a[3], b[1] + b[3]) > max(a[1], b[1]):
                card['problems'].append(f'regions {r["key"]} and {o["key"]} overlap')


# Catalog IDs whose printed card cannot be derived from the ID or title alone;
# each is stated by the collection's own title/README.
PRINTED_OVERRIDES = {
    # The archived filenames and saved IDs say A, but the June 1974 manual
    # verifies the program bytes as B. Keep the printed revision separate.
    ('cards-hp65-standard', 'STD14A'): (14, 'B', 0),
    ('cards-hp65-standard', 'STD15A'): (15, 'B', 0),
    ('cards-hp67-97-ee1', 'EE1-01-output-manual'): (1, 'A', 2),     # "Network Transfer Functions - Output"
    ('cards-hp67-97-ce1', 'CE1-17-manual'): (17, None, 0),
    ('cards-hp67-97-me1', 'ME1-12-manual'): (12, None, 0),
    # "4x4 Matrix Setup" (sides 1-2) and "4x4 Matrix Solutions" (sides 3-4).
    ('cards-hp67-97-math', 'MA07A'): (7, 'A', 1), ('cards-hp67-97-math', 'MA07A-2'): (7, 'A', 1),
    ('cards-hp67-97-math', 'MA07A-3'): (7, 'A', 2), ('cards-hp67-97-math', 'MA07A-4'): (7, 'A', 2),
}
CATALOG_PRINTED = (json.loads((ROOT / 'pacs/card-art/catalog-printed-ids.json').read_text())
                   if (ROOT / 'pacs/card-art/catalog-printed-ids.json').is_file() else {})
TITLE_ID = re.compile(r'^([A-Z]{2,4})1?-(\d{2})([A-Z])(\d?)\b')
TAIL = re.compile(r'^(\d{1,2})([A-Z])(\d?)$')
DIGIT = str.maketrans({'O': '0', 'o': '0', 'D': '0', 'Q': '0', 'I': '1', 'l': '1', 'i': '1', 't': '1',
                       'T': '1', '|': '1', 'S': '5', 's': '5', 'Z': '2', 'z': '2', 'G': '6', 'B': '8', 'g': '9'})
LETTER = {'4': 'A', '8': 'B', 'A': 'A', 'B': 'B', 'C': 'C', 'D': 'D'}


def parse_printed(text, short_program=False):
    """(program, letter, card digit) from an OCR'd printed ID, correcting the
    usual O/0, I/1, 4/A, 8/B confusions by position; None if it does not parse.
    Formats: 'AV 1-01A', 'MED 1-06A1', 'STD 01A', 'SA1-1A', 'BD1-01B', 'NAV-05A1'."""
    t = re.sub(r'\s+', ' ', text or '').strip()
    # Two program digits everywhere except Stress Analysis ('SA1-1A'); without
    # that, 'MATH 2-24' (letter lost) would parse as program 2, card A.
    digits = '{1,2}' if short_program else '{2}'
    # Separator: '-', 'STD ', or a dropped hyphen right after the pac digit
    # ('STAT 118A' for 'STAT 1-18A').
    m = re.search(r'(?:-|STD ?|(?<= \d))\s?([0-9OoDQIlitT|SsZzGBg]' + digits + r')\s?([A-D48])\s?([0-9IlitT|SsZzGg]?)\s*$', t)
    if not m:
        return None
    prog = m.group(1).translate(DIGIT)
    card = m.group(3).translate(DIGIT)
    if not prog.isdigit() or (card and not card.isdigit()):
        return None
    return int(prog), LETTER[m.group(2)], int(card or 0)


def catalog_key(collection, card_id, title):
    """(program, letter or None, card digit) of the printed card a catalog side
    belongs to, from its title's printed ID when present, else its own ID."""
    hp65 = collection.startswith('cards-hp65')
    # HP-67/97 '-2' names side 2 of the same printed card; HP-65 '-n' numbers cards.
    card_only = card_id if hp65 else re.sub(r'-\d$', '', card_id)
    for k in ((collection, card_id), (collection, card_only)):
        if k in PRINTED_OVERRIDES:
            return PRINTED_OVERRIDES[k]
    # Printed IDs that once led the catalog titles, frozen when those titles
    # were shortened (the band heading shows the ID): catalog-printed-ids.json.
    frozen = CATALOG_PRINTED.get(collection, {}).get(card_id)
    m = TITLE_ID.match(frozen or title or '')
    if m:
        return int(m.group(2)), m.group(3), int(m.group(4) or 0)
    base = re.sub(r'-(corrected|manual)$', '', card_id)
    if hp65:
        m = re.match(r'^[A-Za-z]+?(?:1|2)?-?(\d{2})([A-Z])(\d?)(?:-(\d))?$', base)
        if m:   # HP-65 '-1'/'-2' (ee1-additions) number the cards of one program
            return int(m.group(1)), m.group(2), int(m.group(3) or m.group(4) or 0)
        return None
    m = re.match(r'^[A-Z]+?1?-?(\d{2})([A-Z]?)(\d?)$', re.sub(r'-\d$', '', base))
    if m:
        return int(m.group(1)), m.group(2) or None, int(m.group(3) or 0)
    return None


def catalog_sides():
    import xml.etree.ElementTree as ET
    out = []
    for manifest in sorted((ROOT / 'pacs').glob('cards-*/manifest.xml')):
        collection = manifest.parent.name
        if collection not in COLLECTION_MANUALS:
            continue
        for card in ET.parse(manifest).getroot().findall('card'):
            cid, title, fname = card.findtext('id'), card.findtext('title'), card.findtext('file')
            manual = COLLECTION_MANUALS[collection]
            if isinstance(manual, dict):
                manual = next(v for k, v in manual.items() if cid.startswith(k))
            out.append(dict(collection=collection, id=cid, title=title, file=fname, manual=manual,
                            key=catalog_key(collection, cid, title)))
    return out


def norm_title(t):
    t = re.sub(r'\(side \d/\d\)|\(manual[^)]*\)|\(card \d\)', ' ', t or '', flags=re.I)
    t = TITLE_ID.sub(' ', t.strip())
    return re.sub(r'[^A-Z0-9]', '', t.upper())


def title_similarity(a, b):
    import difflib
    a, b = norm_title(a), norm_title(b)
    if not a or not b:
        return 0.0
    ratio = difflib.SequenceMatcher(None, a, b).ratio()
    short, long_ = sorted((a, b), key=len)
    # A scan title that is a prefix-match of a longer catalog title (or the
    # reverse) agrees: e.g. 'STAR DATA 5' / 'Star Data 5 (for Star Line ...)'.
    m = difflib.SequenceMatcher(None, short, long_).find_longest_match(0, len(short), 0, len(long_))
    contained = m.size / len(short) if len(short) >= 8 else 0
    return round(max(ratio, 0.9 * contained), 2)


VERIFICATION = {'65-chemical': 'chemical', '65-ee1': 'ee1', '65-ee2': 'ee2', '65-finance': 'finance',
                '65-machinedesign': 'machine', '65-math2': 'math2', '65-medical': 'medical',
                '65-navigation': 'navigation', '65-standard': 'standard', '65-stat1': 'stat1', '65-stat2': 'stat2',
                '65-stress': 'stress', '65-surveying': 'surveying'}


def expected_keys(manual):
    """(program, card) of every card the manual should show, where known: the
    pac's verification inventory (all sides) plus the shipped catalog sides."""
    keys = {(s['key'][0], s['key'][2]) for s in catalog_sides() if s['manual'] == manual}
    inv = ROOT / f'pacs/verification-hp65-{VERIFICATION.get(manual, "-")}/inventory.json'
    if inv.exists():
        for program in json.loads(inv.read_text()).get('programs', []):
            for sid in program.get('side_ids', []):
                m = re.search(r'-?(\d{1,2})([A-Z])(\d?)$', sid)
                if m:
                    keys.add((int(m.group(1)), int(m.group(3) or 0)))
    return keys


def by_sequence(cards, side, expected=()):
    """An image whose printed ID did not read, lying in page order between the
    nearest identified images below and above this side's program/card, when it
    is the only such image and its title agrees with the catalog title."""
    key = side['key'][0], side['key'][2]
    order = sorted(cards, key=lambda c: (c['page'], c['name']))
    known = [(i, (c['printed'][0], c['printed'][2])) for i, c in enumerate(order) if c.get('printed')]
    lo = max((i for i, k in known if k < key), default=-1)
    hi = min((i for i, k in known if k > key), default=len(order))
    gap = [c for c in order[lo + 1:hi] if not c.get('printed') and c.get('id_box') and c.get('title_ocr')]
    lo_key = known[[i for i, _ in known].index(lo)][1] if lo >= 0 else (0, 0)
    hi_key = known[[i for i, _ in known].index(hi)][1] if hi < len(order) else (999, 9)
    missing = sorted(k for k in expected if lo_key < k < hi_key)
    card = None
    if not gap:
        # Printed out of program order: a unique, clearly agreeing title anywhere.
        loose = sorted(((title_similarity(c.get('title_ocr'), side['title']), c['name'], c) for c in order
                        if not c.get('printed') and c.get('id_box') and c.get('title_ocr')), reverse=True)
        if loose and loose[0][0] >= 0.8 and (len(loose) == 1 or loose[1][0] < 0.5):
            card = loose[0][2]
            card['printed'] = [side['key'][0], side['key'][1] or 'A', side['key'][2]]
            card['printed_by'] = 'title (printed ID unreadable by OCR; out of page order)'
            return card
        return None
    if len(gap) == len(missing) and key in missing:
        # As many unread images as expected cards in the gap: page order.
        card = gap[missing.index(key)]
        if title_similarity(card['title_ocr'], side['title']) < 0.5:
            return None
    else:
        scored = sorted(((title_similarity(c['title_ocr'], side['title']), c['name'], c) for c in gap), reverse=True)
        # One candidate agreeing at >= 0.5, or a clear best (>= 0.6, ahead by 0.15).
        if not scored or scored[0][0] < 0.5 or (len(scored) > 1 and (scored[0][0] < 0.6 or scored[0][0] - scored[1][0] < 0.15)):
            return None
        card = scored[0][2]
    card['printed'] = [side['key'][0], side['key'][1] or 'A', side['key'][2]]
    card['printed_by'] = 'sequence (printed ID unreadable by OCR; title agrees)'
    return card


def join():
    """Every shipped catalog side against the extracted card images of its manual.
    Returns (sides, images): per side its status and image; per image its use."""
    images = {}
    for layout in sorted((ROOT / 'build/card-art/work').glob('*/layout.json')):
        data = json.loads(layout.read_text())
        manual = layout.parent.name
        seen = {}
        # Where the pac's full side list is known, a parse outside it is a misread
        # (e.g. 'STAT 140A2' for STAT 1-10A2) and is treated as unread.
        known = expected_keys(manual) if manual in VERIFICATION else None
        for card in data['cards']:
            card['manual'] = manual
            if known and card.get('printed') and (card['printed'][0], card['printed'][2]) not in known:
                card['id_note'] = f'OCR read the printed ID as {card["printed"]}, not a side of this pac'
                card['printed'] = None
            key = tuple(card['printed']) if card.get('printed') else None
            if key is None:
                card['use'] = 'not a card (no printed ID)'
                continue
            if key in seen:
                card['use'] = f'duplicate of {seen[key]["name"]}'
                continue
            seen[key] = card
            card['use'] = 'unshipped'
        images[manual] = dict(data=data, by_key=seen)
    sides = []
    second = {k: (stem, image, rotate) for stem, cfg in SECOND_SOURCES.items() for k, (image, rotate) in cfg['sides'].items()}
    for side in catalog_sides():
        rec = dict(side)
        source = second.get((side['collection'], side['id']))
        if source and source[0] in images:
            stem, image, rotate = source
            card = next(c for c in images[stem]['data']['cards'] if c['name'] == image + (f'-r{rotate}' if rotate else ''))
            card['use'] = 'shipped'
            rec.update(manual=stem, image=card['name'], printed=card['printed'], id_ocr=card.get('id_ocr'),
                       page=card['page'], title_ocr=None, title_similarity=None,
                       notes=[f'second source {stem}: no manual pictures this card; the real card photographed in '
                              f'its wallet' + (', turned 180 degrees for this side' if rotate else '')
                              + '; layout given in SECOND_SOURCES'])
            if side['key'][1] and card['printed'][1] != side['key'][1]:
                rec['notes'].append(f'printed card letter {card["printed"][1]}, catalog ID letter {side["key"][1]}')
            if card['problems']:
                rec.update(status='image-unusable', reason='; '.join(card['problems']))
            else:
                rec.update(status='art')
            sides.append(rec)
            continue
        prog, letter, cardno = side['key']
        found = images.get(side['manual'])
        if found is None:
            rec.update(status='no-image', reason=f'manual {side["manual"]} not scanned')
            sides.append(rec)
            continue
        cands = [c for k, c in found['by_key'].items() if k[0] == prog and k[2] == cardno]
        single = False
        if not cands and cardno == 1:
            # Card 1 of a program the manual prints as its only card, without a digit.
            single = [c for k, c in found['by_key'].items() if k[0] == prog]
            cands = single if len(single) == 1 and single[0]['printed'][2] == 0 else []
        if not cands:
            seq = by_sequence(found['data']['cards'], side, expected_keys(side['manual']))
            if seq:
                found['by_key'][tuple(seq['printed'])] = seq     # side 2 finds it by key
                cands = [seq]
        exact = [c for c in cands if letter is None or c['printed'][1] == letter]
        pick = exact or cands
        if len(pick) != 1:
            rec.update(status='no-image', reason=('no card image with this printed number' if not pick
                       else 'ambiguous: ' + ', '.join(c['name'] for c in pick)))
            sides.append(rec)
            continue
        card = pick[0]
        card['use'] = 'shipped'
        rec.update(image=card['name'], printed=card['printed'], id_ocr=card['id_ocr'], page=card['page'],
                   title_ocr=card.get('title_ocr'), title_similarity=title_similarity(card.get('title_ocr'), side['title']))
        notes = []
        if letter and card['printed'][1] != letter:
            notes.append(f'printed card letter {card["printed"][1]}, catalog ID letter {letter}')
        if single and cands:
            notes.append('catalog names card 1; the manual prints this program\'s only card without a card digit')
        if card.get('id_note'):
            notes.append(card['id_note'])
        if card.get('printed_by'):
            notes.append('printed ID by ' + card['printed_by'])
        rec['notes'] = notes
        if card['problems']:
            rec.update(status='image-unusable', reason='; '.join(card['problems']))
        else:
            rec.update(status='art')
        sides.append(rec)
    return sides, images


# ---------------------------------------------------------------- sidecars

def manual_sources():
    """manual stem -> (relative path, source URL, sha256), from the pinned fetch list."""
    src = (ROOT / 'tools/fetch_pac_manuals.py').read_text()
    out = {}
    for path, remote, digest in re.findall(r'"(pacs/manuals-[^"]+\.pdf)": \("([^"]+)", "([0-9a-f]{64})"\)', src):
        url = remote if remote.startswith('https://') else 'https://literature.hpcalc.org/community/' + remote
        out[Path(path).stem] = (path, url, digest)
    return out


def bmp_bytes(img):
    import io
    b = io.BytesIO()
    img.convert('RGB').save(b, format='BMP')
    return b.getvalue()


def card_bitmap(manual_path, card):
    """Re-render the page and rebuild the card bitmap exactly as recorded."""
    png = render(ROOT / manual_path, card['page'], card['scale'])
    im = load(png).convert('RGB')
    if card['deskew_millidegrees']:
        im = im.rotate(card['deskew_millidegrees'] / 1000, resample=Image.BICUBIC, fillcolor=(255, 255, 255))
    x, y, w, h = card['crop']
    art = im.crop((x, y, x + w, y + h))
    if family_of(manual_path) == 'hp65':
        art = ImageOps.invert(art)
    if card.get('rotate'):
        assert card['rotate'] == 180, card['rotate']
        art = art.transpose(Image.Transpose.ROTATE_180)     # exact, no resampling
    return png, bmp_bytes(art)


def anchors_xml(card_file, image_sha, card_sha, printed_id, regions):
    import xml.etree.ElementTree as ET
    root = ET.Element('card-art-anchors', {'version': '1', 'card-file': card_file, 'image-sha256': image_sha,
                                           'card-sha256': card_sha, 'printed-id': printed_id})
    rows = ['normal'] + (['shifted'] if any(r['row'] == 'shifted' for r in regions) else [])
    for row in rows:
        for key in 'ABCDE':
            r = next((r for r in regions if r['row'] == row and r['key'] == key), None)
            if r is None:
                ET.SubElement(root, 'region', {'key': key, 'row': row, 'blank': 'true'})
                continue
            x, y, w, h = r['crop']
            e = ET.SubElement(root, 'region', {'key': key, 'row': row, 'x': str(x), 'y': str(y), 'w': str(w),
                                               'h': str(h), 'anchor-x2': str(r['anchor_x2'])})
            for ix, iy, iw, ih in r['ink']:
                ET.SubElement(e, 'ink', {'x': str(ix), 'y': str(iy), 'w': str(iw), 'h': str(ih)})
    ET.indent(root)
    return ET.tostring(root, encoding='utf-8', xml_declaration=True) + b'\n'


def art_xml(card_file, url, source_sha, card, image_sha, page_sha, renderer):
    import xml.etree.ElementTree as ET
    attrs = {'version': '1', 'card-file': card_file, 'source-url': url, 'source-sha256': source_sha,
             'page': str(card['page']), 'render-scale': str(card['scale']), 'crop': ','.join(map(str, card['crop'])),
             'invert': 'true' if card['family'] == 'hp65' else 'false', 'image-sha256': image_sha,
             'page-sha256': page_sha, 'renderer': renderer,
             # Corpus extension, ignored by the v1 loaders: the rendered page was
             # rotated by this many millidegrees (PIL bicubic, white fill, about
             # its center) before the crop. 0 = no rotation.
             'deskew-millidegrees': str(card['deskew_millidegrees'])}
    if card.get('rotate'):
        # Corpus extension, ignored by the v1 loaders: the crop was then turned this many
        # degrees (180: a two-program card shown for its other side, as it is inserted).
        attrs['rotate'] = str(card['rotate'])
    root = ET.Element('card-art', attrs)
    return ET.tostring(root, encoding='utf-8', xml_declaration=True) + b'\n'


# Printed ID form per manual (prefix as printed on that manual's cards; the
# program/card tail comes from the scan). Verified on each manual's cards.
PRINTED_FORMAT = {
    '65-aviation': 'AV 1-{p:02}{l}{c}', '65-chemical': 'CHM E1-{p:02}{l}{c}', '65-ee1': 'EE 1-{p:02}{l}{c}',
    '65-ee2': 'EE 2-{p:02}{l}{c}', '65-finance': 'FIN 1-{p:02}{l}{c}', '65-machinedesign': 'MD1-{p:02}{l}{c}',
    '65-math1': 'MATH 1-{p:02}{l}{c}', '65-math2': 'MATH 2-{p:02}{l}{c}', '65-medical': 'MED 1-{p:02}{l}{c}',
    '65-navigation': 'NAV 1-{p:02}{l}{c}', '65-standard': 'STD {p:02}{l}{c}', '65-stat1': 'STAT 1-{p:02}{l}{c}',
    '65-stat2': 'STAT 2-{p:02}{l}{c}', '65-stress': 'SA1-{p}{l}{c}', '65-surveying': 'SURV 1-{p:02}{l}{c}',
    '67-business': 'BD1-{p:02}{l}{c}', '67-civil': 'CE1-{p:02}{l}{c}', '67-clinical': 'CL1-{p:02}{l}{c}',
    '67-ee': 'EE1-{p:02}{l}{c}', '67-games': 'GA1-{p:02}{l}{c}', '67-math': 'MA1-{p:02}{l}{c}',
    '67-me': 'ME1-{p:02}{l}{c}', '67-navigation': 'NAV-{p:02}{l}{c}', '67-standard': 'SD-{p:02}{l}{c}',
    '67-stat': 'ST1-{p:02}{l}{c}', '67-surveying': 'SU1-{p:02}{l}{c}', '97-standard': 'SD-{p:02}{l}{c}',
}


def printed_id(manual, key):
    prog, letter, cardno = key
    fmt = PRINTED_FORMAT.get(manual)
    if fmt is None:
        raise ValueError(f'no printed-ID format for {manual}')
    return fmt.format(p=prog, l=letter, c=str(cardno) if cardno else '')


def generate(sides, images):
    """Sidecars (pacs/card-art) for every 'art' side."""
    sources = manual_sources()
    renderer = renderer_version()
    cache = {}
    written = 0
    for side in sides:
        if side['status'] != 'art':
            continue
        manual = side['manual']
        path, url, source_sha = sources[manual]
        data = images[manual]['data']
        card = next(c for c in data['cards'] if c['name'] == side['image'])
        card['family'] = data['family']
        if (manual, side['image']) not in cache:
            png, bmp = card_bitmap(path, card)
            if sha256(png) != card['page_sha256']:
                raise ValueError(f'{manual} p{card["page"]}: page render is not reproducible')
            cache[(manual, side['image'])] = (png, bmp)
        png, bmp = cache[(manual, side['image'])]
        card_bytes = (ROOT / 'pacs' / side['collection'] / side['file']).read_bytes()
        pid = printed_id(manual, tuple(side['printed']))
        side['printed_id'] = pid
        art = art_xml(side['file'], url, source_sha, card, sha256(bmp), sha256(png), renderer)
        anchors = anchors_xml(side['file'], sha256(bmp), sha256(card_bytes), pid, card['regions'])
        out = CORPUS / side['collection']
        out.mkdir(parents=True, exist_ok=True)
        (out / (side['file'] + '.art.xml')).write_bytes(art)
        (out / (side['file'] + '.art-anchors.xml')).write_bytes(anchors)
        written += 1
    return written


HAND_LOCATED = CORPUS / 'hand-located.json'


def hand_located():
    return json.loads(HAND_LOCATED.read_text(encoding='utf-8')) if HAND_LOCATED.is_file() else {'manuals': {}, 'sides': []}


def apply_hand_located_sides(sides):
    """The catalog sides' fields set by hand (pacs/card-art/hand-located.json), in place."""
    by_key = {(s['collection'], s['id']): s for s in sides}
    for over in hand_located()['sides']:
        side = by_key[over['collection'], over['id']]
        side.update({k: v for k, v in over.items() if k not in ('collection', 'id')})
        side.pop('printed', None)       # the printed number is the override's printed_id
    return sides


def apply_hand_located_manuals(manuals):
    """The by-hand card images, new manuals and cleared detection failures, in place."""
    sources = manual_sources()
    for name, over in hand_located()['manuals'].items():
        man = manuals.get(name)
        if man is None:
            man = manuals[name] = dict(path=sources[name][0], sha256=sources[name][2],
                                       columns={'offset': 0.147, 'pitch': 0.17}, card_images=[], detection_failures=[])
        added = {c['name'] for c in over['card_images']}
        man['card_images'] = sorted([c for c in man['card_images'] if c['name'] not in added] + over['card_images'],
                                    key=lambda c: (c['page'], c['name']))
        man['detection_failures'] = [f for f in man['detection_failures'] if f['page'] not in over.get('drop_detection_failures', [])]
    return dict(sorted(manuals.items()))


def write_inventory(sides, images):
    """pacs/card-art/inventory.json: per manual every detected image and its use;
    per catalog side its status, image, printed ID and reasons."""
    sources = manual_sources()
    manuals = {}
    for manual, found in sorted(images.items()):
        data = found['data']
        manuals[manual] = dict(
            path=sources[manual][0], sha256=sources[manual][2], columns=data.get('columns'),
            card_images=[dict(name=c['name'], page=c['page'], render_scale=c['scale'], crop=c['crop'],
                              deskew_millidegrees=c['deskew_millidegrees'],
                              printed=printed_id(manual, tuple(c['printed'])) if c.get('printed') else None,
                              id_ocr=c.get('id_ocr'), title_ocr=c.get('title_ocr'), use=c.get('use'),
                              title_strip=c.get('title_strip'), problems=c.get('problems', []))
                         for c in data['cards']],
            detection_failures=data.get('failures', []))
    manuals = apply_hand_located_manuals(manuals)
    out = []
    for s in apply_hand_located_sides(sides):
        rec = {k: s.get(k) for k in ('collection', 'id', 'file', 'title', 'manual', 'status', 'reason', 'image',
                                    'page', 'printed_id', 'title_similarity', 'notes') if s.get(k) is not None}
        if s.get('printed') and not rec.get('printed_id'):
            rec['printed_id'] = printed_id(s['manual'], tuple(s['printed']))
        out.append(rec)
    CORPUS.mkdir(parents=True, exist_ok=True)
    doc = dict(version=1, renderer=renderer_version(), manuals=manuals, sides=out)
    (CORPUS / 'inventory.json').write_text(json.dumps(doc, indent=1, ensure_ascii=False) + '\n')
    return doc


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='command', required=True)
    e = sub.add_parser('extract', help='detect, crop and lay out the card images of manuals')
    e.add_argument('manuals', nargs='*', type=Path)
    sub.add_parser('generate', help='join to the catalog; write inventory and sidecars')
    a = p.parse_args()
    if a.command == 'extract':
        manuals = a.manuals or sorted((ROOT / 'pacs').glob('manuals-hp*/*.pdf'))
        for manual in manuals:
            extract_manual(manual, SECOND_SOURCES.get(Path(manual).stem, {}).get('pages'))
            analyse_manual(manual)
            print('extracted', manual)
    elif a.command == 'generate':
        sides, images = join()
        apply_hand_located_sides(sides)      # before generate: a hand-located side gets no scan sidecars
        n = generate(sides, images)
        write_inventory(sides, images)
        print(f'{n} sides with art sidecars')


if __name__ == '__main__':
    main()
