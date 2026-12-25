#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every program source declares its license (tools/license_inventory.py), and LICENSING.md says so.
CTest license-inventory. New work written for this project is GPL-2.0-or-later. A file under
another license stands in tests/license-kept.txt with that license and the reason: Eric Smith's
files, those that hold or follow code of others, and font data. So neither a new file under another
license nor a changed license of someone else's file passes unseen. The list also has every file that
names Eric Smith as an author: nothing may name him that is not his or holds nothing of his, and no
file that does may lose his name. Files without a declaration are listed in
tests/license-undeclared.txt. A line of a list that no longer applies fails too."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import license_inventory  # noqa: E402

OWN = 'GPL-2.0-or-later'
# The notice of Nonpareil's files, broken where they break it, and one that allows later versions.
ONLY = """under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation.  Note that permission is NOT
granted to redistribute or modify Nonpareil under the terms of any other
version, earlier or later, of the General Public License."""
LATER = """under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation, or (at your option) any
later version."""
NAMES_HIM = re.compile(r'copyright.{0,90}eric (l\. )?smith', re.I)
# Texts that show the program's copyright; the files themselves are not his.
SHOWS = {'lite/pack.py'}


def naming_him():
    """Every file that names Eric Smith in a copyright line."""
    if (ROOT / '.git').exists():
        names = subprocess.run(['git', 'grep', '-l', '-a', '-z', '-i', '-E', NAMES_HIM.pattern], cwd=ROOT, text=True,
                               stdout=subprocess.PIPE, check=True).stdout.split('\0')
    else:
        names = [path.relative_to(ROOT).as_posix() for path in ROOT.rglob('*') if path.is_file() and
                 not path.is_relative_to(ROOT / 'build') and NAMES_HIM.search(path.read_bytes().decode(errors='replace'))]
    return set(names) - {''} - SHOWS


def lines(name):
    return [line.strip() for line in (ROOT / name).read_text().splitlines() if line.strip() and not line.startswith('#')]


def problems(found, kept, undeclared, table, named):
    out = []
    for name, license in sorted(found.items()):
        if license == 'none':
            if name not in undeclared:
                out.append(f'{name}: no license declaration')
        elif name in undeclared:
            out.append(f'{name}: now declared; remove it from tests/license-undeclared.txt')
        elif name in kept:
            if kept[name][0] != license:
                out.append(f'{name}: declares {license}, but tests/license-kept.txt has {kept[name][0]}')
        elif license != OWN:
            out.append(f'{name}: declares {license}; new work is {OWN}, and a file with code of others '
                       'belongs in tests/license-kept.txt')
    for name, (license, reason) in kept.items():
        if name not in found:
            if not (ROOT / name).is_file():
                out.append(f'{name}: listed, but not here')
            elif license_inventory.declared((ROOT / name).read_text(errors='replace')) != license:
                out.append(f'{name}: no longer declares {license}')
        if 'Eric Smith' in reason and name not in named:
            out.append(f'{name}: {reason}, but his copyright is missing')
    out += [f'{name}: listed, but not here' for name in sorted(undeclared - set(found))]
    out += [f'{name}: names Eric Smith as an author; if it holds work of his, tests/license-kept.txt has to say which'
            for name in sorted(named) if 'Eric Smith' not in kept.get(name, ('', ''))[1]]
    counts = {}
    for license in found.values():
        counts[license] = counts.get(license, 0) + 1
    if table != counts:
        out.append(f'LICENSING.md counts {table}, the sources are {counts}')
    return out


def main():
    found = license_inventory.inventory()
    kept = {name: (license, reason) for license, name, reason in (line.split('\t') for line in lines('tests/license-kept.txt'))}
    table = {('none' if license.startswith('No declaration') else license.split(' (')[0]): int(count) for license, count in
             re.findall(r'^\| ([^|]+?) \| (\d+) \|$', (ROOT / 'LICENSING.md').read_text(), re.M)}
    undeclared = set(lines('tests/license-undeclared.txt'))
    named = naming_him()
    failures = problems(found, kept, undeclared, table, named)
    # The check itself must see each kind of fault.
    first = next(name for name in kept if name in found)
    his = next(iter(named))
    for what, planted in {
            'a new file under another license': ({**found, 'native/new.c': 'GPL-3.0-only'}, table, named),
            "a changed license of someone else's file": ({**found, first: OWN}, table, named),
            'a file without a declaration': ({**found, 'native/new.c': 'none'}, table, named),
            'a wrong count': (found, {**table, OWN: 0}, named),
            'a lost name': (found, table, named - {his}),
            'Eric Smith named for work that is not his': (found, table, named | {'native/new.c'})}.items():
        if len(problems(planted[0], kept, undeclared, planted[1], planted[2])) <= len(failures):
            failures.append(f'this test does not notice {what}')
    for sign in ('', '# ', ' * ', '// ', '; '):
        for notice, only in (ONLY, True), (LATER, False):
            license = license_inventory.declared('\n'.join(sign + line for line in notice.splitlines()))
            if (license == 'GPL-3.0-only') != only:
                failures.append(f'a notice of version 3 {"only" if only else "or later"} after "{sign}" is read as {license}')
    for failure in failures:
        print('FAIL', failure)
    print(f'{len(found)} program sources, {len(undeclared)} without a declaration, {len(set(kept) & set(found))} under another license than {OWN}; '
          f'{len(named)} files name Eric Smith')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
