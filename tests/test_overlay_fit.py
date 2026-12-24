#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check every built-in overlay on the bundled and Adaptive HP-41 faces.

`np-overlay-test fit` measures the rendered legends for centering, keyboard ring
clearance, key well clearance, and spacing. Run from CTest as overlay-fit.
"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    test, *faces = sys.argv[1:]
    for model in ('41c', '41cv', '41cx'):
        for suffix in ('', '-landscape', '-blanknut', '-blanknut-landscape'):
            faces.append(str(ROOT / f'pacs/adaptive/faces/{model}-adaptive/{model}{suffix}.face'))
    r = subprocess.run([test, 'fit', *faces], cwd=ROOT, capture_output=True, text=True)
    sys.stdout.write(r.stdout)
    sys.stderr.write(r.stderr)
    print('PASS' if r.returncode == 0 else 'FAIL', 'overlay fit:', len(faces), 'faces')
    sys.exit(r.returncode)


if __name__ == '__main__':
    main()
