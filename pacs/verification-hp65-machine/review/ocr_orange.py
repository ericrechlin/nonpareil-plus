#!/usr/bin/env python3
"""Pac-local OCR second reader for Machine Design Pac 1 pages where the shared reader's
orange-rule box finder (tools/hp65_listing_check.py --page) does not find 9 rules.

Same method as the shared reader (300 dpi render, orange-rule boxes, tesseract on each CODE
column), but rules are found with a lower column threshold, so a faint middle rule is kept.
Navigation only: it never edits a transcription and is never a source.
usage: ocr_orange.py MANUAL.pdf PDF_PAGE TRANSCRIPTION
"""
import re, subprocess, sys, tempfile
from pathlib import Path
import numpy as np
from PIL import Image
sys.path.insert(0, str(Path(__file__).resolve().parents[3]/'tools'))
import hp65_listing_check as chk


def rules(png, limit):
    rgb = np.array(Image.open(png).convert('RGB')).astype(int)
    orange = (rgb[..., 0] > 150) & (rgb[..., 0] - rgb[..., 2] > 60)
    h, w = orange.shape
    pos = [i for i, v in enumerate(orange.sum(0)) if v > h * limit]
    groups = []
    for p in pos:
        if groups and p - groups[-1][-1] <= 8: groups[-1].append(p)
        else: groups.append([p])
    return orange, [(g[0], g[-1]) for g in groups]


def boxes(png):
    for limit in (0.15, 0.12, 0.10, 0.08, 0.06):
        orange, v = rules(png, limit)
        if len(v) == 9: break
    else:
        raise SystemExit(f'no 9-rule layout found: {v}')
    h = orange.shape[0]
    out = []
    for i in range(0, 9, 3):
        left, middle, right = v[i:i+3]
        column = orange[:, left[0]:left[1]+1].any(1)
        ys = [y for y in range(h) if column[y]]
        top, bottom = ys[0], ys[-1]
        across = orange[top:bottom, left[1]:right[0]].sum(1)
        header = top + next(y for y in range(40, bottom-top) if across[y] > (right[0]-left[1])*0.8)
        out.append((middle[1]+3, header+6, right[0]-3, bottom-4))   # KEYS | CODE: CODE is second
    return out


def main():
    pdf, page, transcription = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    with tempfile.TemporaryDirectory() as t:
        subprocess.run(['pdftoppm', '-r', '300', '-f', str(page), '-l', str(page), '-png', pdf, f'{t}/p'], check=True)
        png = next(Path(t).glob('p-*.png'))
        im = Image.open(png); cols = []
        for b in boxes(png):
            im.crop(b).convert('L').save(f'{t}/c.png')
            text = subprocess.run(['tesseract', f'{t}/c.png', '-', '--psm', '6', '-c', 'tessedit_char_whitelist=0123456789 '],
                                  check=True, capture_output=True, text=True).stdout
            cols.append([x for x in (' '.join(re.findall(r'\d\d', l)) for l in text.splitlines() if l.strip()) if x])
    print('OCR column lengths', [len(c) for c in cols])
    mine = chk.parse(transcription); d = 0
    for ci, (m, o) in enumerate(zip(mine, cols)):
        for ri, (n, code, keys) in enumerate([r for r in m if r[1] is not None]):
            other = o[ri] if ri < len(o) else None
            if other != code:
                d += 1; print(f'OCR-DIFF col {ci+1} row {ri+1} (line {n}): mine {code!r} OCR {other!r}')
    print(f'{Path(transcription).name}: {d} OCR disagreements')


if __name__ == '__main__':
    main()
