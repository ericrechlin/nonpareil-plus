#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the opt-in rollover input helper; does not install or run it."""
import argparse
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--sdk', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
sdk = args.sdk.resolve()
output = args.output.resolve()
source = Path(__file__).resolve().parents[1] / 'tests/android/RolloverInput.java'
platform = sdk / 'platforms/android-35'
classpath = ':'.join(str(platform / name) for name in
                     ('android.jar', 'uiautomator.jar', 'optional/android.test.base.jar'))
with tempfile.TemporaryDirectory(prefix='np-rollover-build-') as temp:
    root = Path(temp)
    classes = root / 'classes'
    dex = root / 'dex'
    classes.mkdir()
    dex.mkdir()
    subprocess.run(['javac', '--release', '8', '-cp', classpath,
                    '-d', str(classes), str(source)], check=True)
    jar = root / 'classes.jar'
    subprocess.run(['jar', 'cf', str(jar), '-C', str(classes), '.'], check=True)
    subprocess.run([str(sdk / 'build-tools/35.0.0/d8'), '--min-api', '26',
                    '--output', str(dex), str(jar)], check=True)
    output.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(['jar', 'cf', str(output), '-C', str(dex), 'classes.dex'], check=True)
print(output)
