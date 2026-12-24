#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the Android Time-module continuity policy test on the host JDK."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='np-time-continuity-') as temp:
    subprocess.run(['javac', '-d', temp,
                    str(root/'android/app/src/main/java/org/nonpareil/plus/TimeContinuity.java'),
                    str(root/'tests/java/TimeContinuityTest.java')], check=True)
    subprocess.run(['java', '-cp', temp, 'org.nonpareil.plus.TimeContinuityTest'], check=True)
