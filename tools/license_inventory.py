#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The license each program source declares, as LICENSING.md summarizes it.

Reads the SPDX tag, or else the GPL notice in the header, of every C, C++, Flex,
Bison, JavaScript and Java source of the simulator and its frontends,
Nonpareil-Lite included.
    python3 tools/license_inventory.py            # counts per license
    python3 tools/license_inventory.py --list ID  # the files with one license
"""
from fnmatch import fnmatchcase
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
PATTERNS = ('src/*.c', 'src/*.h', 'src/*.y', 'src/*.l', 'src/*.inc', 'native/*.c', 'native/*.h',
            'native/*.cpp', 'native/*.inc', 'web/*.js', 'lite/*.c', 'lite/*.h', 'lite/*.js', 'android/app/src/main/java/*.java')
SPDX = re.compile(r'SPDX-License-Identifier:\s*([A-Za-z0-9.+-]+(?:\s+OR\s+[A-Za-z0-9.+-]+)*)')

COMMENT = re.compile(r'^[ \t]*(?:#+|//+|/\*+|\*+/?|;+)', re.M)


def declared(text):
    head = text[:4000]
    match = SPDX.search(head)
    if match:
        return match.group(1)
    flat = ' '.join(COMMENT.sub(' ', head).split())   # a notice runs over several lines
    if re.search(r'General Public License,? version 3', flat, re.I):
        return 'GPL-3.0-only' if re.search(r'NOT granted|any other version', flat) else 'GPL-3.0'
    if re.search(r'General Public License,? version 2', flat, re.I):
        return 'GPL-2.0-only' if re.search(r'not granting permission|any later version', flat, re.I) \
            else 'GPL-2.0'
    if re.search(r'version 2 of the License, or', flat):
        return 'GPL-2.0-or-later'
    return 'none'


def inventory(root=ROOT):
    if (root / '.git').exists():
        names = subprocess.check_output(['git', 'ls-files', '--', *PATTERNS], cwd=root, text=True).splitlines()
    else:
        directories = {root / pattern.rsplit('/', 1)[0] for pattern in PATTERNS}
        files = {path.relative_to(root).as_posix() for directory in directories
                 for path in directory.rglob('*') if path.is_file()}
        names = sorted(name for name in files if any(fnmatchcase(name, pattern) for pattern in PATTERNS))
    return {name: declared((root / name).read_text(errors='replace')) for name in names}


if __name__ == '__main__':
    found = inventory()
    if sys.argv[1:2] == ['--list']:
        for name, license in sorted(found.items()):
            if license == sys.argv[2]:
                print(name)
    else:
        counts = {}
        for license in found.values():
            counts[license] = counts.get(license, 0) + 1
        for license, count in sorted(counts.items(), key=lambda item: -item[1]):
            print(f'{count:5} {license}')
