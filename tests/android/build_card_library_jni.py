#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the standalone Android card-library JNI acceptance helper after assembleDebug."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--sdk', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parents[2]
android_jar = args.sdk / 'platforms/android-35/android.jar'
app_classes = root / 'android/app/build/intermediates/javac/debug/compileDebugJavaWithJavac/classes'
if not app_classes.is_dir():
    parser.error('Build the isolated Android app first (assembleDebug).')
d8 = args.sdk / 'build-tools/35.0.0/d8'
args.output.parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='np-card-jni-') as temporary:
    directory = Path(temporary)
    classes = directory / 'classes'
    dex = directory / 'dex'
    classes.mkdir()
    dex.mkdir()
    subprocess.run(['javac', '-source', '8', '-target', '8', '-cp',
                    str(android_jar) + ':' + str(app_classes), '-d', str(classes),
                    str(root / 'tests/android/CardLibraryJniTest.java')], check=True)
    subprocess.run([str(d8), '--lib', str(android_jar), '--output', str(dex),
                    *map(str, classes.rglob('*.class'))], check=True)
    with zipfile.ZipFile(args.output, 'w') as output:
        output.write(dex / 'classes.dex', 'classes.dex')
print(args.output)
