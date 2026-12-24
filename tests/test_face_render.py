#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Native np_render frames of the adaptive 15C at the six PoC sizes.

    test_face_render.py NP_FACE_TEST ADAPTIVE_KML GOLDEN [--run] [--write]

Each frame is a freshly opened calculator (switched off) rendered at that
size; with --run, after it has run 0.5 s (models switched on by default show
their steady display: the adaptive HP-10, 65 and 67). SHA-256 of the BGRA bytes must equal GOLDEN; tools/test_web_adaptive.py
checks the browser canvas against the same file (native == web).
"""
import hashlib
import subprocess
import sys
import tempfile
from pathlib import Path

flags = sys.argv[4:]
if len(sys.argv) < 4 or set(flags) - {'--run', '--write'}:
    sys.exit(__doc__)
test, kml, golden = sys.argv[1:4]
with tempfile.TemporaryDirectory() as d:
    subprocess.run([test, 'render-raw', kml, d] + (['run'] if '--run' in flags else []), check=True,
                   capture_output=True)
    lines = []
    for size in ['558x350', '1116x700', '2232x1400', '900x350', '558x600', '300x188']:
        data = (Path(d) / f'{size}.bgra').read_bytes()
        lines.append(f'{size} {hashlib.sha256(data).hexdigest()}')
text = '\n'.join(lines) + '\n'
if '--write' in flags:
    Path(golden).write_text(text)
    print(text, end='')
    sys.exit(0)
want = Path(golden).read_text()
if text != want:
    sys.exit('FAIL native render differs from ' + golden + ':\n' + text)
print('PASS native np_render frames match', golden)
