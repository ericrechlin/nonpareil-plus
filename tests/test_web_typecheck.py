#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""web/app.js passes `tsc --noEmit` (// @ts-check plus the JSDoc types in the file).

    test_web_typecheck.py

Runs `npx -y -p typescript@5 tsc -p web/tsconfig.json`. Skips (exit 77) when node/npx is
absent or typescript cannot be fetched (no network and no npm cache), so a machine without
them is not failed for it. Type errors fail with tsc's output.
"""
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
npx = shutil.which('npx')
if not npx or not shutil.which('node'):
    print('skip: node/npx not found')
    sys.exit(77)
r = subprocess.run([npx, '-y', '-p', 'typescript@5', 'tsc', '-p', str(ROOT / 'web/tsconfig.json')],
                   capture_output=True, text=True, timeout=600)
out = r.stdout + r.stderr
if r.returncode and 'error TS' not in out:   # npx itself failed: offline, registry down, ...
    print('skip: could not run typescript via npx:\n' + out[-600:])
    sys.exit(77)
if r.returncode:
    print(out)
    sys.exit(1)
print('web/app.js: no type errors')
