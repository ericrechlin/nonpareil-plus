#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Paint a face with the native renderer, optionally beside a photograph.

    /usr/bin/python3 tools/compare_face.py MODEL [--photo PATH]
        [--region x,y,w,h | --corner tl|tr|bl|br|nameplate|display|keyrow N]
        [--scale S] [--variant V] [--landscape | --portrait] [--size WxH]
        [--tool PATH] -o OUT.png

The face is painted by build/native-small/np-face-test (`paint FACE OUT.bgra W H`), the
same rasterizer the apps use, so the embedded private-use glyphs (keycap symbols, the HP
roundel) are drawn; the SVG preview in tools/face-svg cannot draw them.

MODEL names a face under pacs/adaptive/faces (or nui/*/*/face for the stock faces) as
<MODEL>.face: 15c, 41cx, 25c, 35-v3, 01, 10 ... --variant V picks <MODEL>-V.face (41C
blanknut), --landscape / --portrait the -landscape / -portrait face.

Regions are in the face's design pixels (the `size` line of the .face file), whatever
--scale or --size paint it at, so the same numbers keep meaning the same part of the face:
  --region x,y,w,h   an explicit box
  --corner tl|tr|bl|br   that corner, 35% of the face wide and tall
  --corner display   the LCD window (the face's `display` line), with a small margin
  --corner keyrow N  the Nth row of keys from the top (1 is the top row), with a margin
                     (and room above for the gold legends)
  --corner nameplate the HEWLETT-PACKARD strip (logo, wordmark, model number), found from
                     the face's text records: the spaced one-glyph runs of one colour and
                     size lowest on the face, the logo_* shapes and the text beside them
Without a region the whole face is shown.

--photo PATH: the photograph is cropped to the same fractions of ITS width and height
(so it should show the whole face, square to the camera), then both are scaled to the
same height and placed side by side, face on the left. --scale S paints the face S times
its design size (default 2 for a region, 1 for the whole face) so a small crop is not
tiny. --size WxH paints at that size instead (the layout adapts to the aspect), and the
region fractions are then taken on the painted size.
"""
import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

try:
    from PIL import Image
except ImportError:   # ~/.local python3.11 has no PIL; /usr/bin/python3 does
    import os
    if sys.executable != '/usr/bin/python3' and os.path.exists('/usr/bin/python3'):
        os.execv('/usr/bin/python3', ['/usr/bin/python3', *sys.argv])
    raise

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from regen_all import find_tool  # noqa: E402  (the same np-face-test lookup)


def find_face(model, variant, orientation):
    stem = model + (f'-{variant}' if variant else '') + (f'-{orientation}' if orientation else '')
    for where in (f'pacs/adaptive/faces/**/{stem}.face', f'nui/**/face/{stem}.face'):
        hits = sorted(ROOT.glob(where))
        if hits:
            return hits[0]
    sys.exit(f'no face {stem}.face under pacs/adaptive/faces or nui/*/*/face '
             f'(models: {", ".join(sorted({p.stem for p in ROOT.glob("pacs/adaptive/faces/**/*.face")})[:40])} ...)')


def parse_face(path):
    """The design size, the display box and the key boxes of a .face file."""
    size = display = None
    keys = []
    global TEXTS, LOGOS
    TEXTS, LOGOS = [], []
    for line in path.read_text(encoding='utf-8').splitlines():
        t = line.split()
        if not t:
            continue
        if t[0] == 'size' and size is None:
            size = (float(t[1]), float(t[2]))
        elif t[0] == 'display' and display is None:
            display = tuple(map(float, t[1:5]))
        elif t[0] == 'text' and len(t) >= 7:
            m = re.findall(r'"([^"]*)"', line)
            try:
                TEXTS.append((float(t[1]), float(t[2]), float(t[3]), t[4], t[5], m[-1] if m else ''))
            except ValueError:
                pass
        elif t[0] in ('rect', 'ellipse') and 'fill' in t and t[t.index('fill') + 1].startswith('logo'):
            LOGOS.append(tuple(map(float, t[1:5])))
        elif t[0] == 'key' and len(t) >= 6:
            try:
                keys.append(tuple(map(float, t[2:6])))
            except ValueError:
                pass
    if size is None:
        sys.exit(f'{path}: no size line')
    return size, display, keys


TEXTS, LOGOS = [], []   # filled by parse_face: (x, y, size, colour, align, string), logo boxes


def wordmark(size):
    """Box of the HEWLETT-PACKARD strip: the spaced single-glyph text runs (one colour, size and
    baseline, 8 or more; the 41 and Spice set the letters as private-use glyphs, so only the
    records' positions are used, never their strings) lowest on the face, the HP logo shapes
    (logo_* fills) and the other text on the same baseline (the model number), plus a margin."""
    W, H = size
    groups = {}
    for x, y, sz, col, al, st in TEXTS:
        if len(st) == 1 and y > H * 0.5:
            groups.setdefault((col, sz, round(y, 1)), []).append((x, y, sz))
    runs = [v for v in groups.values() if len(v) >= 8]
    if not runs:
        return None
    run = max(runs, key=lambda v: v[0][1])
    y, sz = run[0][1], run[0][2]
    boxes = [(x - sz * .5, y - sz * .8, sz, sz * 1.1) for x, _, _ in run]
    boxes += [b for b in LOGOS if abs(b[1] + b[3] / 2 - y) < sz * 2]
    for x, ty, tsz, col, al, st in TEXTS:   # the model number and the like, on the same baseline
        if st and abs(ty - y) < sz * .6 and ty > H * 0.5:
            w = len(st) * tsz * .65
            x0 = x - w / 2 if al == 'center' else x - w if al == 'right' else x
            boxes.append((x0, ty - tsz * .8, w, tsz * 1.1))
    if not any(b in LOGOS for b in boxes):   # a logo drawn as paths (41, 15C): take room for it on the left
        boxes.append((min(b[0] for b in boxes) - sz * 4, y - sz, sz, sz))
    return bbox(boxes, sz * .6, size)


def key_rows(keys):
    """Keys grouped into rows by their vertical centre, top row first."""
    rows = []
    for k in sorted(keys, key=lambda k: k[1] + k[3] / 2):
        c = k[1] + k[3] / 2
        if rows and abs(c - rows[-1][0]) < k[3] * 0.5:
            rows[-1][1].append(k)
        else:
            rows.append([c, [k]])
    return [r[1] for r in rows]


def bbox(boxes, margin, size):
    x0 = min(b[0] for b in boxes) - margin
    y0 = min(b[1] for b in boxes) - margin
    x1 = max(b[0] + b[2] for b in boxes) + margin
    y1 = max(b[1] + b[3] for b in boxes) + margin
    return max(0, x0), max(0, y0), min(size[0], x1) - max(0, x0), min(size[1], y1) - max(0, y0)


def region_for(args, size, display, keys):
    W, H = size
    if args.region:
        try:
            x, y, w, h = map(float, args.region.split(','))
        except ValueError:
            sys.exit('--region wants x,y,w,h')
        return x, y, w, h
    c = args.corner
    if c is None:
        return 0, 0, W, H
    if c in ('tl', 'tr', 'bl', 'br'):
        w, h = W * .35, H * .35
        return (0 if c[1] == 'l' else W - w), (0 if c[0] == 't' else H - h), w, h
    if c == 'display':
        if not display:
            sys.exit('this face has no display line')
        return bbox([display], 6, size)
    if c == 'keyrow':
        rows = key_rows(keys)
        if not rows:
            sys.exit('this face has no keys')
        if not args.row or not 1 <= args.row <= len(rows):
            sys.exit(f'keyrow N: N from 1 to {len(rows)}')
        x, y, w, h = bbox(rows[args.row - 1], 4, size)
        top = min(y, h * 0.4)   # the gold legends sit above the keys
        return x, y - top, w, h + top
    if c == 'nameplate':
        box = wordmark(size)
        if not box:
            sys.exit('no wordmark text records found on this face; pass --region')
        return box
    sys.exit('unknown corner ' + c)


def paint(tool, face, w, h):
    with tempfile.TemporaryDirectory() as d:
        raw = Path(d) / 'face.bgra'
        cmd = [str(tool), 'paint', str(face), str(raw)] + ([str(w), str(h)] if w else [])
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode:
            sys.exit(f'np-face-test paint failed ({tool}):\n{r.stdout}{r.stderr}')
        pw, ph = map(int, r.stdout.split())
        return Image.frombytes('RGBA', (pw, ph), raw.read_bytes(), 'raw', 'BGRA').convert('RGB')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0], formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument('model')
    ap.add_argument('--photo', type=Path)
    ap.add_argument('--region')
    ap.add_argument('--corner', nargs='+', metavar='WHERE',
                    help='tl|tr|bl|br|nameplate|display|keyrow N')
    ap.add_argument('--scale', type=float)
    ap.add_argument('--size', help='paint at WxH instead of the design size')
    ap.add_argument('--variant')
    g = ap.add_mutually_exclusive_group()
    g.add_argument('--landscape', action='store_true')
    g.add_argument('--portrait', action='store_true')
    ap.add_argument('--tool', type=Path, help='np-face-test (default: build/native-small/, $NP_FACE_TEST)')
    ap.add_argument('-o', '--output', type=Path, required=True)
    args = ap.parse_args()
    args.row = None
    if args.corner:
        args.row = int(args.corner[1]) if len(args.corner) > 1 and args.corner[1].isdigit() else None
        args.corner = args.corner[0]
        if args.corner not in ('tl', 'tr', 'bl', 'br', 'nameplate', 'display', 'keyrow'):
            ap.error('--corner: tl, tr, bl, br, nameplate, display or keyrow N')
        if args.corner == 'keyrow' and args.row is None:
            ap.error('--corner keyrow wants a row number')
    if args.region and args.corner:
        ap.error('--region and --corner are exclusive')

    face = find_face(args.model, args.variant, 'landscape' if args.landscape else 'portrait' if args.portrait else None)
    tool = find_tool(args.tool)
    if not tool.is_file():
        sys.exit(f'np-face-test not found at {tool}; build it (ninja np-face-test in build/native-small) or pass --tool')
    (dw, dh), display, keys = parse_face(face)
    painted_size = None
    if args.size:
        painted_size = tuple(int(v) for v in args.size.lower().split('x'))
    scale = args.scale or (2.0 if (args.region or args.corner) else 1.0)
    pw, ph = painted_size or (round(dw * scale), round(dh * scale))
    img = paint(tool, face, pw, ph)
    x, y, w, h = region_for(args, (dw, dh), display, keys)
    fx, fy, fw, fh = x / dw, y / dh, w / dw, h / dh          # fractions of the whole face
    box = lambda im: tuple(round(v) for v in (fx * im.width, fy * im.height,
                                              (fx + fw) * im.width, (fy + fh) * im.height))
    left = img.crop(box(img))
    out = left
    if args.photo:
        photo = Image.open(args.photo).convert('RGB')
        right = photo.crop(box(photo))
        right = right.resize((max(1, round(right.width * left.height / right.height)), left.height), Image.LANCZOS)
        gap = 8
        out = Image.new('RGB', (left.width + gap + right.width, left.height), (40, 40, 40))
        out.paste(left, (0, 0))
        out.paste(right, (left.width + gap, 0))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    out.save(args.output)
    print(f'{face.relative_to(ROOT)}: face {img.width}x{img.height}, region {x:.0f},{y:.0f},{w:.0f},{h:.0f} '
          f'(design px) -> {args.output} {out.width}x{out.height}')


if __name__ == '__main__':
    main()
