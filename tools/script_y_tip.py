#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Apply the redrawn y to tools/data/continuous-memory.json.

The step before (tools/script_tail_y.py) redrew the tail into the M and the y
from the before/after; his bottom cell there still carried a hooked,
locally thick descender tip.  The before/after
(255-continuous.png) redraws the y's descender once
more - a clean taper to a point, no hook, no blob at the turn.  The same
splice machinery: the bottom after cell aligns to the trace's own frame at
22.6 px/mm (IoU 0.74), the y region is cut out between the r-y junction
(unchanged ink) and the letter's end, and the ink is traced in
(marching squares as tools/trace_script.py); everything else keeps the
existing outlines byte for byte.

    python3 -I tools/script_y_tip.py REFERENCE_PNG TAIL_TRACE_JSON > DATA_JSON
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import trace_script  # noqa: E402

SCALE = 22.6          # px per mm of the render
AFTER_B = (539, 136)  # the bottom after cell's window into the canvas
INK = 140
Y_BOX = (31.2, 34.7)  # from the r-y junction to past the y's right edge
PAD = 10.0
UP = 4

Y_TIP_NOTE = ('the y descender redrawn from the '
              'before/after (255-continuous.png at 22.6 px/mm, '
              f'the bottom after cell traced between x {Y_BOX[0]}-{Y_BOX[1]} mm; '
              'tools/script_y_tip.py)')


def render(outlines, scale, pad=PAD):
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
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    ref = np.asarray(Image.open(sys.argv[1]).convert('L'))
    data = json.loads(Path(sys.argv[2]).read_text())
    outlines = data['outlines']
    scale = SCALE * UP
    cur = render(outlines, scale)
    canvas = np.zeros(cur.shape, dtype=bool)
    cell = ref[135:300, 500:]
    # The grayscale PNG already uses 0–255 samples. Rescaling them
    # before conversion would wrap the shades and trace the background.
    big = Image.fromarray(cell).resize(
        (cell.shape[1] * UP, cell.shape[0] * UP), Image.BICUBIC)
    m = np.asarray(big, dtype=float) > INK
    h, w = m.shape
    canvas[AFTER_B[1] * UP:AFTER_B[1] * UP + h, AFTER_B[0] * UP:AFTER_B[0] * UP + w] |= m
    mm = lambda x: int(round((x + PAD) * scale))
    mm_y = lambda y: int(round((y + PAD) * scale))
    # his cell's top rows carry slivers of the row above's descenders and its
    # bottom edge can catch the crop: only the script's own band is taken
    canvas[:mm_y(-1.8), :] = False   # the y region needs ink only from the r-y junction down
    canvas[mm_y(3.6):, :] = False
    box = slice(mm(Y_BOX[0]), mm(Y_BOX[1]))
    composite = cur.copy()
    composite[:, box] = canvas[:, box]
    trace_script.EPSILON = 1.2
    trace_script.MIN_AREA = 100
    loops = trace_script.outlines(composite.astype(float), 0.5)

    def in_box_mm(pt):
        return Y_BOX[0] <= pt[0] <= Y_BOX[1]

    kept = [[list(p) for p in l] for l in outlines if not any(in_box_mm(p) for p in l)]
    fresh = [[[round((x - PAD * scale) / scale, 3), round((y - PAD * scale) / scale, 3)]
              for x, y in l] for l in loops
             if any(Y_BOX[0] <= (x - PAD * scale) / scale <= Y_BOX[1] for x, y in l)]
    out = kept + fresh
    xs = [p[0] for l in out for p in l]
    ys = [p[1] for l in out for p in l]
    data = dict(data)
    data['outlines'] = out
    data['width_mm'] = round(max(xs) - min(xs), 3)
    data['height_mm'] = round(max(ys) - min(ys), 3)
    data['y_redrawn'] = Y_TIP_NOTE
    json.dump(data, sys.stdout, indent=None, separators=(',', ':'))
    print()


if __name__ == '__main__':
    main()
