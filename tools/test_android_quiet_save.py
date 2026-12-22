#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the test of when the Android app saves on the host JDK."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='np-quiet-save-') as temp:
    subprocess.run(['javac', '-d', temp,
                    str(root/'android/app/src/main/java/org/nonpareil/plus/QuietSave.java'),
                    str(root/'tests/java/QuietSaveTest.java')], check=True)
    subprocess.run(['java', '-cp', temp, 'org.nonpareil.plus.QuietSaveTest'], check=True)
