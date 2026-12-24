#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare tools/test_windows_adaptive_frames.ps1's captures with the native
renderer (0.16).

    python3 -I tools/compare_win32_frames.py NP_FACE_TEST CALCULATORS CAPTURES > compare-native.txt

For every CAPTURES/<model>-<W>x<H>.png: np-face-test state
CALCULATORS/<model>-adaptive/<model>.kml W H (the skin opened, sized and run
0.5 s, as the Win32 window was) and the two frames compared pixel for pixel.
Prints one line per capture with the number of differing pixels and exits 1
if any differ.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image


def main():
    tool, calcs, caps = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3])
    worst = 0
    for png in sorted(caps.glob('*.png')):
        m = re.fullmatch(r'(.+)-(\d+)x(\d+)\.png', png.name)
        if not m:
            continue
        model, w, h = m.group(1), int(m.group(2)), int(m.group(3))
        with tempfile.TemporaryDirectory() as d:
            raw = Path(d) / 'f.raw'
            subprocess.run([tool, 'state', str(calcs / f'{model}-adaptive' / f'{model}.kml'), str(w), str(h), str(raw)],
                           check=True, capture_output=True)
            native = Image.frombytes('RGBA', (w, h), raw.read_bytes(), 'raw', 'BGRA').convert('RGB')
        win = Image.open(png).convert('RGB')
        a, b = native.tobytes(), win.tobytes()
        diff = sum(1 for i in range(0, len(a), 3) if a[i:i + 3] != b[i:i + 3]) if win.size == native.size else w * h
        worst = max(worst, diff)
        print(f'{png.name}: {diff} of {w * h} pixels differ')
    sys.exit(1 if worst else 0)


if __name__ == '__main__':
    main()
