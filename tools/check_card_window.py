#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every card band lands inside the printed card window (0.14 HP-65/67 faces).

    check_card_window.py --calculators build/all-calculators --sheet build/native/np-card-geometry

For the stock and landscape HP-65 and HP-67, at 100 % and 75 %: the band that
np-card-geometry computes (the production np_card_geometry_make, as every
frontend uses) must lie inside the face's card window, the rectangle drawn
with "fill window" in nui/classic/<model>/face/<model>.face. The landscape
skin is the stock face scaled 2x and translated by tools/layouts.py; the
window is mapped with the same transform, taken from the A key the tool reports
in both skins. Read-only, so it runs as a CTest. At 75 % both are scaled,
so one pixel of rounding is allowed.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--calculators', type=Path, required=True)
p.add_argument('--sheet', type=Path, required=True)
a = p.parse_args()
failures, lines = [], []


def band(kml, fraction):
    out = subprocess.run([str(a.sheet), str(kml), str(fraction)], capture_output=True, text=True, check=True)
    geometry = json.loads(out.stdout.splitlines()[0])
    return geometry['band'], geometry['skin'], geometry['keys'][0]


def inside(inner, outer, slack):
    x, y, w, h = inner
    X, Y, W, H = outer
    return x >= X - slack and y >= Y - slack and x + w <= X + W + slack and y + h <= Y + H + slack


for model in ('65', '67'):
    face = (ROOT / f'nui/classic/{model}/face/{model}.face').read_text(encoding='utf-8')
    window = next(tuple(map(float, l.split()[1:5])) for l in face.splitlines()
                  if l.startswith('rect ') and 'fill window' in l)
    _, _, stock_key = band(a.calculators / model / f'{model}.kml', 1000)
    variant = a.calculators / f'{model}-landscape'
    # The A key is scaled exactly (2x) and translated with the window.
    _, _, landscape_key = band(variant / f'{model}.kml', 1000)
    scale = 2
    if landscape_key[2:] != [scale * v for v in stock_key[2:]]:
        failures.append(f'HP-{model}: landscape A key {landscape_key} is not {stock_key} at 2x')
    tx = landscape_key[0] - scale * stock_key[0]
    ty = landscape_key[1] - scale * stock_key[1]
    for orientation, kml, win in (
            ('stock', a.calculators / model / f'{model}.kml', window),
            ('landscape', variant / f'{model}.kml',
             (tx + scale * window[0], ty + scale * window[1], scale * window[2], scale * window[3]))):
        for fraction in (1000, 750):
            b, skin, _ = band(kml, fraction)
            f = fraction / 1000
            w = tuple(v * f for v in win)
            ok = inside(b, w, 0 if fraction == 1000 else 1)
            lines.append(f'HP-{model} {orientation} {fraction // 10}%: band {b} in window '
                         f'({w[0]:.1f},{w[1]:.1f},{w[2]:.1f},{w[3]:.1f}) of {skin[0]}x{skin[1]}: '
                         + ('inside' if ok else 'OUTSIDE'))
            if not ok:
                failures.append(lines[-1])
print('\n'.join(lines))
if failures:
    sys.exit('FAIL: ' + '; '.join(failures))
print('PASS: every HP-65/67 card band lies inside its card window (stock, landscape; 100 %, 75 %)')
