#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Aviation Pac's printed asterisk, whole beside key A's label (193).

    test_card_star.py NP_CARD_VECTOR_RENDER

The HP-65 Aviation Pac prints a small six-armed asterisk on the left of every
card ("An asterisk on the left side of the card is a reminder to initialize by
pressing [g] [·Y]" — Aviation Pac manual, p. 3; the mark is on the scans in
pacs/card-art, e.g. AV 1-02A at 0.091-0.102 of the strip's width beside the ↓
of ↓TIME). The drawn card (native/card_vector.c "star:") must print it whole:
a compact star about 0.05 of the card's height, its middle on the label's
first line, a small gap left of that line's ink — not the old fixed mark a
full label row above the label, which read as the top half of an asterisk.

Renders AV 1-02A and AV 1-01A with np-card-vector-render (no manual needed)
and measures the ink. Fails on the pre-change placement.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print('SKIP: Pillow is not installed for', sys.executable)
    sys.exit(77)

ROOT = Path(__file__).resolve().parents[1]
TOOL = sys.argv[1]
CARDS = ROOT / 'pacs/card-vector/cards-hp65-aviation.cards'
WIDTH = 560
# The card is drawn 6.45:1 from a 6.19:1 template; on the HP-65 the difference comes out above the
# title, so a template fraction f of the height is f * R - (R - 1) of the card's (README.md there).
R = 6.45 / 6.19
fails = 0


def row(f):
    return f * R - (R - 1)


def check(ok, what):
    global fails
    if not ok:
        fails += 1
        print('FAIL', what)


def components(im, x0, x1, y0, y1):
    """Ink components in the box, as (x0, y0, x1, y1) bounding boxes of
    8-connected ink pixels: the HP-65 card prints white on black (ink > 96)."""
    seen = set()
    out = []
    for y in range(y0, y1):
        for x in range(x0, x1):
            if im.getpixel((x, y)) <= 96 or (x, y) in seen:
                continue
            stack, box = [(x, y)], [x, y, x, y]
            seen.add((x, y))
            while stack:
                cx, cy = stack.pop()
                for dx in (-1, 0, 1):
                    for dy in (-1, 0, 1):
                        nx, ny = cx + dx, cy + dy
                        if x0 <= nx < x1 and y0 <= ny < y1 and (nx, ny) not in seen \
                           and im.getpixel((nx, ny)) > 96:
                            seen.add((nx, ny))
                            stack.append((nx, ny))
                            box[0] = min(box[0], nx); box[1] = min(box[1], ny)
                            box[2] = max(box[2], nx); box[3] = max(box[3], ny)
            out.append(tuple(box))
    return sorted(out)


with tempfile.TemporaryDirectory() as d:
    for side, label_left in (('AV1-02A', 'the ↓ of ↓TIME'), ('AV1-01A', 'FUEL')):
        png = Path(d) / f'{side}.png'
        subprocess.run([TOOL, str(CARDS), side, str(WIDTH), str(png)], check=True, capture_output=True)
        im = Image.open(png).convert('L')
        W, H = im.size
        T = H * R               # the template's height: sizes are of it
        # Key A's label column, from the badge's right edge to past the key
        # centre: the label's first line and anything left of it.
        x0, x1 = int(0.056 * W), int(0.145 * W)
        y0, y1 = int(row(0.38) * H), int(row(0.70) * H)
        comps = components(im, x0, x1, y0, y1)
        check(len(comps) >= 2, f'{side}: fewer than two ink marks in key A\'s column: {comps}')
        if len(comps) < 2:
            continue
        star, label = comps[0], comps[-1]     # leftmost mark, rightmost = the label's line 1
        sw, sh = star[2] - star[0] + 1, star[3] - star[1] + 1
        gap = label[0] - star[2] - 1
        # Whole: a compact star (the scans': about 0.05 H tall and as wide).
        check(3 <= sh <= 0.08 * T and sw <= 0.08 * T,
              f'{side}: the star is {sw}x{sh} px, not a compact mark beside {label_left}')
        # Beside the label, not floating a row above it: the star's span
        # reaches down into the label's first line (the old mark stopped
        # above it, which read as half an asterisk).
        check(star[3] >= label[1] - 2,
              f'{side}: the star (y {star[1]}-{star[3]}) sits above {label_left} (y from {label[1]}), cut off from it')
        check(star[1] >= row(0.44) * H,
              f'{side}: the star starts at y {star[1]} of {H}, a label row above {label_left}')
        check(6 <= gap <= 0.05 * W,
              f'{side}: the star is {gap} px from {label_left}, not a small gap left of its ink')

print('PASS' if not fails else f'{fails} FAILURES', '(193: the Aviation Pac asterisk, whole beside the label)')
sys.exit(1 if fails else 0)
