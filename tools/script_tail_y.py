#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Apply the redrawn tail to tools/data/continuous-memory.json.

The before/after (script-tail-reference.png, 1000x300, light script on a
dark field) is two zoomed screenshots per row; the four cells each align to
the traced outlines' own frame at 22.6 px/mm (brute-force IoU on the ink):
the after cell of the top row holds the redrawn tail into the M (canvas
window x=539), the after cell of the bottom row the redrawn y (x=544). The
tail and the y are cut out of the current outlines between white space and
unchanged ink and replaced by the after cells' ink traced there (marching
squares as in tools/trace_script.py), so the rest of the emblem keeps the
photograph's trace untouched:

    python3 -I tools/script_tail_y.py REFERENCE_PNG > DATA_JSON

The cut at the M's stem and at the r-y junction falls on ink the before and
the after share, and the outer cuts fall in white space, so the splice is
invisible; the traced pieces carry the antialiased edges at his render's
resolution (0.044 mm/px, finer than the 1975 photograph's 0.097).
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import trace_script  # noqa: E402  (contours/outlines/simplify)

REF = 'script-tail-reference.png'
SCALE = 22.6          # px per mm of the render (the word gap's width)
AFTER_T = (539, 153)  # the after cells' windows into the outlines' canvas
AFTER_B = (544, 138)
INK = 140             # his antialiased ink's mid level (bg 44, script 208)
# The replaced regions (mm from the script's left edge): the tail from the
# word gap's white into the M's stem, the y from the r-y junction (its
# narrowest unchanged ink) past its right edge.
TAIL_BOX = (18.4, 21.2)
Y_BOX = (31.2, 34.9)
PAD = 10.0            # mm of canvas round the script
UP = 4                # the composite is traced at 4x the scale


def render(outlines, scale, pad=PAD):
    """The outlines filled by nonzero winding: each loop drawn on its own
    layer and XORed in, so a counter wound against its outline stays open."""
    w = max(p[0] for p in (q for l in outlines for q in l)) + 2 * pad
    h = 2 * pad + max(abs(p[1]) for p in (q for l in outlines for q in l))
    acc = Image.new('1', (int(w * scale) + 1, int(h * scale) + 1), 0)
    for loop in outlines:
        layer = Image.new('1', acc.size, 0)
        ImageDraw.Draw(layer).polygon(
            [((p[0] + pad) * scale, (p[1] + pad) * scale) for p in loop], fill=1)
        acc = ImageChops.logical_xor(acc, layer)
    return np.asarray(acc, dtype=bool)


def main():
    ref = np.asarray(Image.open(sys.argv[1] if len(sys.argv) > 1 else REF).convert('L'), dtype=float)
    data = json.loads((Path(__file__).resolve().parent / 'data' / 'continuous-memory.json').read_text())
    outlines = data['outlines']
    scale = SCALE * UP
    cur = render(outlines, scale)
    # his after cells into the canvas, bicubic so his edges stay smooth at 4x
    canvas = np.zeros(cur.shape, dtype=bool)
    for (x0, y0), cell in ((AFTER_T, ref[0:125, 500:1000]), (AFTER_B, ref[135:300, 500:1000])):
        big = Image.fromarray(cell).resize((cell.shape[1] * UP, cell.shape[0] * UP), Image.BICUBIC)
        m = np.asarray(big, dtype=float) > INK
        h, w = m.shape
        canvas[y0 * UP:y0 * UP + h, x0 * UP:x0 * UP + w] |= m
    mm = lambda x: int(round((x + PAD) * scale))
    mm_y = lambda y: int(round((y + PAD) * scale))
    box = lambda x: slice(mm(x[0]), mm(x[1]))
    # his bottom cells carry slivers of the row above's descenders at their
    # top edge: only the script's own band (y -3.0..+3.2 mm) is taken over
    canvas[:mm_y(-3.0), :] = False
    canvas[mm_y(3.2):, :] = False
    composite = cur.copy()
    for b in (TAIL_BOX, Y_BOX):
        composite[:, box(b)] = canvas[:, box(b)]
    # trace as trace_script does, at this scale's own epsilon and speck size
    trace_script.EPSILON = 1.2                      # 0.013 mm
    trace_script.MIN_AREA = 100                     # the photograph trace's 0.0125 mm^2
    loops = trace_script.outlines(composite.astype(float), 0.5)
    # Keep the photograph's own loops where nothing changed: the retraced
    # composite's loops replace an old one only where they reach into a
    # replaced region; everywhere else the original trace stays as it was.
    def in_box_mm(pt):
        return any(b[0] <= pt[0] <= b[1] for b in (TAIL_BOX, Y_BOX))
    kept = [[list(p) for p in l] for l in outlines if not any(in_box_mm(p) for p in l)]
    fresh = [[[round((x - PAD * scale) / scale, 3), round((y - PAD * scale) / scale, 3)]
              for x, y in l] for l in loops
             if any(TAIL_BOX[0] <= (x - PAD * scale) / scale <= TAIL_BOX[1]
                    or Y_BOX[0] <= (x - PAD * scale) / scale <= Y_BOX[1] for x, y in l)]
    out = kept + fresh
    xs = [p[0] for l in out for p in l]
    ys = [p[1] for l in out for p in l]
    data = dict(data)
    data['outlines'] = out
    data['width_mm'] = round(max(xs) - min(xs), 3)
    data['height_mm'] = round(max(ys) - min(ys), 3)
    data['tail_redrawn'] = ('the tail into the M and the y redrawn from the '
                        'before/after (script-tail-reference.png at 22.6 px/mm, the after cells traced '
                        f'between x {TAIL_BOX[0]}-{TAIL_BOX[1]} and {Y_BOX[0]}-{Y_BOX[1]} mm; '
                        'tools/script_tail_y.py)')
    data.pop('joins', None)          # the joined ribbons were in the replaced tail
    data.pop('item_182', None)
    data.pop('item_211', None)
    json.dump(data, sys.stdout, indent=None, separators=(',', ':'))
    print()


if __name__ == '__main__':
    main()
