#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the test of which state backups the Android app keeps on the host JDK."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='np-state-backups-') as temp:
    folder = Path(temp, 'files')
    folder.mkdir()
    subprocess.run(['javac', '-d', temp,
                    str(root/'android/app/src/main/java/org/nonpareil/plus/StateBackups.java'),
                    str(root/'tests/java/StateBackupsTest.java')], check=True)
    subprocess.run(['java', '-cp', temp, 'org.nonpareil.plus.StateBackupsTest', str(folder)], check=True)
