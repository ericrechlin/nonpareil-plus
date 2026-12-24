#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a debug APK whose calculator assets have no stock (bitmap) folders,
for 0.16 step 1: only calculators/<id>-adaptive/ (and the shared
modules/, LICENSES/, models.json) are packaged.

The prepared Android assets (android/app/src/main/assets/calculators, from
tools/prepare_all.py) are moved aside for the build and always put back. The
asset verifier, which still requires stock folders (steps 2 and 3 of the move to adaptive faces only), is
skipped for this build only. Pass --output for the APK.
"""
import argparse, os, shutil, subprocess, sys, tempfile
from pathlib import Path

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--gradle', default='/tmp/np-gradle/gradle-8.11.1/bin/gradle')
p.add_argument('--sdk', default='/tmp/np-android-sdk')
a = p.parse_args()
root = Path(__file__).resolve().parents[2]
assets = root/'android/app/src/main/assets/calculators'
assert (assets/'models.json').is_file(), 'Prepare the Android assets first (tools/prepare_all.py)'
keep = lambda d: d.name.endswith('-adaptive') or d.name in ('modules', 'LICENSES') or not d.is_dir()
aside = Path(tempfile.mkdtemp(prefix='np-stock-aside-', dir=root/'build'))
moved = []
try:
    for d in sorted(assets.iterdir()):
        if not keep(d):
            shutil.move(str(d), str(aside/d.name)); moved.append(d.name)
    left = sorted(d.name for d in assets.iterdir() if d.is_dir())
    assert left and all(n.endswith('-adaptive') or n in ('modules', 'LICENSES') for n in left), left
    print('stock folders set aside:', len(moved), '; adaptive folders packaged:', sum(n.endswith('-adaptive') for n in left), flush=True)
    env = dict(os.environ, ANDROID_HOME=a.sdk)
    subprocess.run([a.gradle, '--no-daemon', '--offline', '--max-workers=4', ':app:assembleDebug', '-x', 'verifyCalculatorAssets', '-q'],
                   cwd=root/'android', env=env, check=True)
    a.output.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy(root/'android/app/build/outputs/apk/debug/app-debug.apk', a.output)
    print(a.output, flush=True)
finally:
    for name in moved:
        shutil.move(str(aside/name), str(assets/name))
    aside.rmdir()
    print('stock folders restored:', len(moved), flush=True)
