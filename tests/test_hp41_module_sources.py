#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The bundled HP-41 modules are the files their provenance records.

roms/MODULES-provenance.md, the provenance file shipped in the modules folder,
gives every bundled module (native/hp41_ports.c, np_standard_modules) one row
with its SHA-256, and no other; each staged file must match it. The
third-party modules come from hp41.org's module library: the four converted
from the library's ROM images (roms/41-modules/rom-conversions.tsv) must be
those images converted (tools/hp41_rom2mod.py --check). Their provenance names
hp41.org, never a person's archive or list: the provenance files and the
catalog's source fields must not. Host-only.
"""
import hashlib
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from prepare_models import MODULE_SOURCES, standard_modules  # noqa: E402

MODULES = ROOT / 'roms/41-modules'
# What module provenance must not credit: a person's archive or list (Eric
# Smith's Nonpareil, where the 82143A comes from, is not that).
NOT_PROVENANCE = re.compile(r'\bEric\b(?! Smith| L\. Smith)|Rechlin|hp41modules|user-attachments|\.zip\b(?<!V41R9O-Source\.zip)')
PROVENANCE_FILES = (ROOT / 'roms/MODULES-provenance.md', MODULES / 'README.md', MODULES / 'rom-conversions.tsv',
                    MODULES / 'hp41org-modules.tsv', MODULES / 'hp41org-match.tsv')


def table_rows(path):
    """{first cell: [cells]} of the Markdown table rows of path."""
    rows = {}
    for line in path.read_text().splitlines():
        cells = [cell.strip() for cell in line.strip().strip('|').split('|')]
        if line.startswith('| ') and cells[0] not in ('File', '---'):
            rows.setdefault(cells[0], []).append(cells)
    return rows


def check_wording(failures):
    for path in PROVENANCE_FILES:
        for n, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
            if NOT_PROVENANCE.search(line):
                failures.append(f'{path.relative_to(ROOT)}:{n} credits a person or an archive: {line.strip()[:100]}')
    catalog = MODULES / 'browser-catalog.tsv'
    lines = catalog.read_text(encoding='utf-8').splitlines()
    head = next(line.split('\t') for line in lines if line.startswith('file\t'))
    fields = [head.index(c) for c in ('source', 'source_url', 'field_sources')]
    for n, line in enumerate(lines, 1):
        cells = line.split('\t')
        if line.startswith('#') or cells == head:
            continue
        for i in fields:
            if NOT_PROVENANCE.search(cells[i]):
                failures.append(f'{catalog.relative_to(ROOT)}:{n} {head[i]} credits a person or an archive: {cells[i][:100]}')


def main():
    failures = []
    bundled = standard_modules()
    rows = {file: [cells[-1] for cells in found]
            for file, found in table_rows(ROOT / 'roms/MODULES-provenance.md').items()}
    third_party = 0
    for part, file, display, title in bundled:
        third_party += not display.startswith('HP ')
        source = next((folder / file for folder in MODULE_SOURCES if (folder / file).is_file()), None)
        if source is None:
            failures.append(f'{file} is missing')
        elif rows.get(file) != [f'`{hashlib.sha256(source.read_bytes()).hexdigest()}`']:
            failures.append(f'roms/MODULES-provenance.md does not give {file} one row with its SHA-256')
    unknown = sorted(set(rows) - {file for part, file, display, title in bundled})
    if unknown:
        failures.append(f'roms/MODULES-provenance.md lists modules that are not bundled: {unknown}')
    # every module file in roms/41-modules is bundled (none left over)
    files = {p.name for p in MODULES.iterdir() if p.suffix.lower() == '.mod'}
    extra = sorted(files - {file for part, file, display, title in bundled}
                   - {'HPIL-DEV.MOD'})   # loaded by the HP-IL tests only (README)
    if extra:
        failures.append(f'{MODULES.relative_to(ROOT)} has module files that are not bundled: {extra}')
    run = subprocess.run([sys.executable, str(ROOT / 'tools/hp41_rom2mod.py'), '--check'],
                         capture_output=True, text=True)
    if run.returncode:
        failures.append('tools/hp41_rom2mod.py --check: ' + (run.stdout + run.stderr).strip()[-300:])
    check_wording(failures)
    for failure in failures:
        print('FAIL ' + failure)
    print(f'{"FAIL" if failures else "PASS"} HP-41 module sources: {len(bundled)} bundled, {third_party} third-party, '
          f'{len(failures)} failures')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
