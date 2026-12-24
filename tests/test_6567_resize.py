#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-65, HP-67 and HP-10 adaptive faces resize at arbitrary ratios (the HP-10's portrait face now).

    test_6567_resize.py NP_FACE_TEST KML FACE

Declares the same stretch range as the other adaptive faces, and renders the
KML at a super-portrait, a square and a wide window (np-face-test render-one).
The case must fill each window: the letterbox colour (the canvas behind the
case) stays a fringe beside the case's sides - under 8 % of the pixels, the
share left by narrowing the faceplate (the gray shell back to
its pre-205 0.024; it was tuned to 3 % when the case filled more of the
canvas) - so no strap or band shows above or below the faceplate.
Non-interactive: it renders offscreen only.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

if len(sys.argv) != 4:
    sys.exit(__doc__)
test, kml, face = sys.argv[1:4]
failures = []
if not any(l.strip() == 'aspect free' for l in Path(face).read_text(encoding='utf-8').splitlines()):
    failures.append(f'{face}: no "aspect free" (a face fills every window)')
letterbox = bytes((0x1b, 0x1b, 0x1b))    # the face's letterbox colour (CASE_COLOURS)
with tempfile.TemporaryDirectory() as d:
    for w, h in [(260, 1000), (600, 600), (900, 300)]:
        out = Path(d) / f'{w}x{h}.bgra'
        r = subprocess.run([test, 'render-one', kml, str(w), str(h), str(out)], capture_output=True)
        if r.returncode != 0 or not out.exists():
            failures.append(f'{w}x{h}: render-one failed ({r.returncode})')
            continue
        data = out.read_bytes()
        if len(data) != w * h * 4:
            failures.append(f'{w}x{h}: {len(data)} bytes, not {w * h * 4}')
            continue
        # BGRA: the letterbox colour is B,G,R = 1b,1b,1b.
        n = sum(1 for i in range(0, len(data), 4) if data[i:i + 3] == letterbox)
        share = n / (w * h)
        if share >= 0.08:
            failures.append(f'{w}x{h}: {100 * share:.1f} % letterbox (a strap above or below the faceplate?)')
for f in failures:
    print('FAIL', f)
if not failures:
    print(f'PASS {Path(kml).stem}: stretches to 260x1000, 600x600 and 900x300 with the case filling the window')
sys.exit(1 if failures else 0)
