#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare tools/test_windows_back_faceplate.ps1's captures with the core's
back label.

    python3 -I tools/compare_win32_back.py BACK_DUMP CAPTURES > compare-back.txt

BACK_DUMP MODEL W H OUT prints w h and writes np_back_diagram_render_view's
label for a W x H client, letterboxed as native/win32.c paint_back places it
(a small host program over libnonpareil_core). For each capture: the label
is compared pixel for pixel where paint_back puts it, and the letterbox
around it must be RGB(30,30,30). The captures are of the Back Label window.
Settled captures (<model>-<W>x<H>.png,
-drag-pause, -drag-release, -remembered) must match exactly; -drag-mid (the
last paint
stretched while a drag is live) is reported, and must differ from the exact
paint (else the stretch path was not taken); -front must not be the back.
Exits 1 on any settled difference.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image


def main():
    dump, caps = sys.argv[1], Path(sys.argv[2])
    worst = 0
    for png in sorted(caps.glob('*.png')):
        model, rest = png.stem.split('-', 1)
        im = Image.open(png).convert('RGB')
        W, H = im.size
        with tempfile.TemporaryDirectory() as d:
            raw = Path(d) / 'b.bgra'
            w, h = map(int, subprocess.run([dump, model, str(W), str(H), str(raw)], check=True, capture_output=True,
                                           text=True).stdout.split())
            label = Image.frombytes('RGBA', (w, h), raw.read_bytes(), 'raw', 'BGRA').convert('RGB')
        x0, y0 = (W - w) // 2, (H - h) // 2
        a = im.crop((x0, y0, x0 + w, y0 + h)).tobytes()
        b = label.tobytes()
        diff = sum(1 for i in range(0, len(a), 3) if a[i:i + 3] != b[i:i + 3])
        px = im.load()
        border = [px[x, y] for x, y in ((0, 0), (W - 1, H - 1), (W // 2, max(0, y0 - 1)), (max(0, x0 - 1), H // 2))
                  if not (x0 <= x < x0 + w and y0 <= y < y0 + h)]
        letterbox = all(p == (30, 30, 30) for p in border)
        kind = 'front' if rest == 'front' else 'drag-mid' if rest == 'drag-mid' else 'settled'
        if kind == 'settled':
            bad = diff > 0 or not letterbox
            worst = max(worst, int(bad))
            verdict = 'OK' if not bad else 'DIFFERS'
        elif kind == 'drag-mid':
            verdict = 'stretched' if diff > 0 else 'NOT STRETCHED (exact)'
            worst = max(worst, int(diff == 0))
        else:
            verdict = 'front shown' if diff > w * h // 4 else 'STILL THE BACK'
            worst = max(worst, int(diff <= w * h // 4))
        print(f'{png.name}: {W}x{H}, label {w}x{h} at {x0},{y0}: {diff} of {w * h} pixels differ; '
              f'letterbox {"30,30,30" if letterbox else "WRONG"}: {verdict}')
    sys.exit(1 if worst else 0)


if __name__ == '__main__':
    main()
