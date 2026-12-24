#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Reading aid: crop HP-97 printed program listings out of a pac manual scan.

Extracts one PDF page's embedded 400 ppi scan (pdfimages), finds the ruled
listing table, and writes the two step/mnemonic columns as overlapping strips
(plus optional zooms) for visual transcription. Produces images only; it does
not read or interpret any glyph.

usage: pac_listing_crops.py <manual.pdf> <pdf-page> <out-dir> [--parts N]
       pac_listing_crops.py <manual.pdf> <pdf-page> <out-dir> --zoom L|R STEP_FRACTION_START STEP_FRACTION_END
"""
import argparse
import subprocess
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image


def page_image(pdf, page, directory):
    subprocess.run(['pdfimages', '-png', '-f', str(page), '-l', str(page), str(pdf),
                    str(Path(directory) / 'img')], check=True)
    images = sorted(Path(directory).glob('img-*.png'))
    assert images, 'no embedded image on page'
    return Image.open(max(images, key=lambda p: Image.open(p).size[0] * Image.open(p).size[1])).convert('L')


def rules(a):
    H, W = a.shape
    colsum = a.sum(0)
    v = [x for x in range(W) if colsum[x] > 0.5 * colsum.max()]
    groups = []
    for x in v:
        if groups and x - groups[-1][-1] <= 6:
            groups[-1].append(x)
        else:
            groups.append([x])
    vx = [int(np.mean(g)) for g in groups]
    left, right = vx[0], vx[-1]
    rowsum = a[:, left:right].sum(1)
    hl = [y for y in range(H) if rowsum[y] > 0.3 * (right - left)]
    hg = []
    for y in hl:
        if hg and y - hg[-1][-1] <= 6:
            hg[-1].append(y)
        else:
            hg.append([y])
    hy = [int(np.mean(g)) for g in hg]
    rule = a[:, left - 3:left + 4].any(1)
    start = next(y for y in range(H) if rule[y:y + 300].mean() > 0.9)
    top = min(hy, key=lambda y: abs(y - start))
    bottom = [y for y in hy if y > top + 500][0]
    mid = min(vx[1:-1], key=lambda x: abs(x - (left + right) / 2))
    first = [x for x in vx if x > left + 20][0]
    second = [x for x in vx if x > mid + 20][0]
    return top, bottom, (left, first), (mid, second), right


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('pdf'); ap.add_argument('page', type=int); ap.add_argument('out')
    ap.add_argument('--parts', type=int, default=3)
    ap.add_argument('--comments', action='store_true', help='include the comment column')
    ap.add_argument('--zoom', nargs=3, metavar=('COL', 'FROM', 'TO'))
    args = ap.parse_args()
    out = Path(args.out); out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        im = page_image(args.pdf, args.page, d)
    a = np.array(im) < 128
    top, bottom, c1, c2, right = rules(a)
    if args.comments:
        c1, c2 = (c1[0], c2[0]), (c2[0], right)
    if args.zoom:
        col, f0, f1 = args.zoom[0], float(args.zoom[1]), float(args.zoom[2])
        xa, xb = c1 if col == 'L' else c2
        ya = int(top + (bottom - top) * f0); yb = int(top + (bottom - top) * f1)
        crop = im.crop((xa, ya, xb, yb))
        crop = crop.resize((crop.size[0] * 2, crop.size[1] * 2), Image.LANCZOS)
        name = out / f'p{args.page:03}-{col}-zoom-{f0:.2f}-{f1:.2f}.png'
        crop.save(name); print(name); return
    for name, (xa, xb) in (('L', c1), ('R', c2)):
        for i in range(args.parts):
            ya = top + (bottom - top) * i // args.parts - 14
            yb = top + (bottom - top) * (i + 1) // args.parts + 14
            path = out / f'p{args.page:03}-{name}{i}.png'
            im.crop((xa, max(ya, top), xb, min(yb, bottom))).save(path)
            print(path)


if __name__ == '__main__':
    main()
