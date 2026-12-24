#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the Android paper font cells test on the host JDK:
with the HP printer font on, the ROM glyphs the font replaces are
emptied from the dot image before it is scaled (PaperCells.withoutFontCells)."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='np-paper-cells-') as temp:
    subprocess.run(['javac', '-Xlint:-options', '-d', temp,
                    str(root/'android/app/src/main/java/org/nonpareil/plus/PaperCells.java'),
                    str(root/'tests/java/PaperCellsTest.java')], check=True)
    subprocess.run(['java', '-cp', temp, 'org.nonpareil.plus.PaperCellsTest'], check=True)
