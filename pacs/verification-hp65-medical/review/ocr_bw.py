#!/usr/bin/env python3
"""Pac-local OCR second reader for the black-and-white HP-65 Medical Pac listing scans.

Finds the black CODE|KEYS boxes (three long vertical rules per box) on a 300 dpi
render and has tesseract read each CODE column. Navigation only; never a source.
usage: pdftoppm -r 300 -f <pdf page> -l <pdf page> -png 65-medical.pdf p; ocr_bw.py p-<page>.png [TRANSCRIPTION]
"""
import re, subprocess, sys, tempfile
from pathlib import Path
import numpy as np
from PIL import Image


def longest_run(col, gap=10):
    """Longest vertical run of dark pixels, bridging gaps up to `gap` pixels."""
    ys = np.flatnonzero(col)
    if not len(ys): return 0, 0
    best = (0, 0); start = prev = ys[0]
    for y in ys[1:]:
        if y - prev > gap:
            if prev - start > best[0]: best = (prev - start, start)
            start = y
        prev = y
    if prev - start > best[0]: best = (prev - start, start)
    return best


def segments(line, w, minlen=150):
    segs = []; x = 0
    while x < w:
        if line[x]:
            s0 = x
            while x < w and line[x:x+4].any(): x += 1
            if x - s0 > minlen: segs.append((s0, x))
        x += 1
    return segs


def boxes(png):
    g = np.array(Image.open(png).convert('L')).astype(int)
    dark = g < 128
    h, w = dark.shape
    found = []
    for y in range(150, h // 3):
        for l, r in segments(dark[y], w):
            if r - l > 400 or r - l < 200: continue
            edge = lambda xs: max(longest_run(dark[y:, x], gap=25)[0] for x in xs)
            if edge(range(l, l+5)) < 500 or edge(range(r-5, r+1)) < 500: continue
            if not any(a - 30 < l < b or a < r < b + 30 for a, b, _ in found):
                found.append((l, r, y))
    out = []
    for left, right, top_y in sorted(found):
        if right - left > 400: continue
        # snap left/right to the strongest vertical rule near the top rule's ends
        def snap(x0, xs):
            runs = {x: longest_run(dark[top_y:, x], gap=25)[0] for x in xs}
            good = [x for x in xs if runs[x] >= 700]
            return min(good, key=lambda x: abs(x - x0)) if good else x0
        left = snap(left, range(max(0, left-45), left+15))
        right = snap(right, range(right-15, min(w, right+45)))
        rows = dark[:, left+10:right-10].sum(1)
        width = right - left - 20
        hdr_y = next(y for y in range(top_y + 25, h) if rows[y] > width * 0.8)
        def end(xs):
            return max(sum(longest_run(dark[:, x], gap=25)) for x in xs)
        bottom = min(end(range(left-1, left+5)), end(range(right-5, right+1)))
        head = dark[top_y+4:hdr_y-4, :].sum(0)
        mid = max(range(left + 50, right - 50), key=lambda x: head[x])
        out.append({'code': (left+7, hdr_y+6, mid-3, bottom-4), 'keys': (mid+4, hdr_y+6, right-6, bottom-4)})
    return out


def ocr(png):
    im = Image.open(png)
    res = []
    with tempfile.TemporaryDirectory() as t:
        for b in boxes(png):
            crop = Path(t)/'c.png'
            im.crop(b['code']).convert('L').save(crop)
            text = subprocess.run(['tesseract', str(crop), '-', '--psm', '6', '-c',
                                   'tessedit_char_whitelist=0123456789 '],
                                  check=True, capture_output=True, text=True).stdout
            lines = [' '.join(re.findall(r'\d\d', l)) for l in text.splitlines() if l.strip()]
            res.append([l for l in lines if l])
    return res


if __name__ == '__main__':
    cols = ocr(sys.argv[1])
    print('OCR column lengths', [len(c) for c in cols])
    if len(sys.argv) > 2:
        sys.path.insert(0, str(Path(__file__).resolve().parents[3]/'tools'))
        import hp65_listing_check as chk
        mine = chk.parse(sys.argv[2])
        d = 0
        for ci, (m, o) in enumerate(zip(mine, cols)):
            rows = [r for r in m if r[1] is not None]
            for ri, (n, code, keys) in enumerate(rows):
                other = o[ri] if ri < len(o) else None
                if other != code:
                    d += 1
                    print(f'OCR-DIFF col {ci+1} row {ri+1} (line {n}): mine {code!r} OCR {other!r}')
        print(f'{Path(sys.argv[2]).name}: {d} OCR disagreements')
    else:
        for c in cols: print(c)
