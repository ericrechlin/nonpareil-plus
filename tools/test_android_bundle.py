#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Test portable Android V41 ZIP handling using the host JDK."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='np-v41-bundle-') as temp:
    subprocess.run(['javac', '-d', temp,
                    str(root/'android/app/src/main/java/org/nonpareil/plus/V41Bundle.java'),
                    str(root/'tests/java/V41BundleTest.java')], check=True)
    subprocess.run(['java', '-cp', temp, 'org.nonpareil.plus.V41BundleTest', temp], check=True)
with tempfile.TemporaryDirectory(prefix='np-calc-bundle-') as temp:
    subprocess.run(['javac', '-d', temp,
                    str(root/'android/app/src/main/java/org/nonpareil/plus/CalculatorBundle.java'),
                    str(root/'tests/java/CalculatorBundleTest.java')], check=True)
    subprocess.run(['java', '-cp', temp, 'org.nonpareil.plus.CalculatorBundleTest', temp], check=True)
