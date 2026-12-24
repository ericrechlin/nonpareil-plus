#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise Android's portable selector against the prepared Voyager assets."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
assets = Path(sys.argv[1]).resolve()
models = json.loads((assets / 'models.json').read_text())['models']
voyagers = ('10c', '11c', '12c', '15c', '16c')
for model in models:
    if model['id'] in voyagers:
        assert model['default_skin'] == 'adaptive', model['id']
        expected = ['dmstyle', 'ce'] if model['id'] in ('15c', '16c') else ['dmstyle']
        assert [v['variant'] for v in model['appearance_variants']] == expected, model['id']
with tempfile.TemporaryDirectory(prefix='np-dm-android-') as tmp:
    temp = Path(tmp)
    # The device layout (tools/runtime_layout.py): faces under faceplates/, firmware under calculators/<model>/.
    (temp / 'faceplates').symlink_to(assets, target_is_directory=True)
    (temp / 'calculators').symlink_to(assets, target_is_directory=True)
    subprocess.run([sys.argv[2], '-d', tmp,
                    root / 'android/app/src/main/java/org/nonpareil/plus/CalculatorBundle.java',
                    root / 'tests/java/DmStyleSelectionTest.java'], check=True)
    subprocess.run([sys.argv[3], '-cp', tmp, 'org.nonpareil.plus.DmStyleSelectionTest',
                    tmp, *voyagers], check=True)
