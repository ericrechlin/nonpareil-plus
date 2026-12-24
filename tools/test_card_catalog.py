#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Open every shipped manifest with the real native parser; no ROM required."""
import argparse
import copy
from pathlib import Path
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    args = parser.parse_args()
    binary = args.binary.resolve()
    manifests = sorted((ROOT / 'pacs').glob('*/manifest.xml'))
    if not manifests:
        raise RuntimeError('No runtime manifests found')
    failures, total = [], 0
    for path in manifests:
        count = len(ET.parse(path).getroot().findall('card'))
        result = subprocess.run([str(binary), str(path), str(count)],
                                capture_output=True, text=True, timeout=30)
        if result.returncode:
            failures.append(result.stderr or str(path))
        total += count
    # Boundary controls use real card bytes and only change temporary metadata.
    source = manifests[0]
    original = ET.parse(source).getroot()
    card = original.find('card')
    if card is None:
        raise RuntimeError('Boundary fixture requires a real card')
    with tempfile.TemporaryDirectory(prefix='np-catalog-fields-') as directory:
        directory = Path(directory)
        shutil.copyfile(source.parent / card.findtext('file'),
                        directory / card.findtext('file'))
        for provenance, accepted in [('x' * 255, True), ('x' * 256, False),
                                     ('é' * 127 + 'x', True), ('é' * 128, False)]:
            root = ET.Element('library', version='1')
            for pac in original.findall('pac'):
                root.append(copy.deepcopy(pac))
            entry = copy.deepcopy(card)
            entry.find('provenance').text = provenance
            root.append(entry)
            path = directory / 'manifest.xml'
            ET.ElementTree(root).write(path, encoding='utf-8', xml_declaration=True)
            result = subprocess.run([str(binary), str(path), '1'],
                                    capture_output=True, text=True, timeout=30)
            if result.returncode != (0 if accepted else 1) or (
                    not accepted and 'Native manifest rejected:' not in result.stderr):
                raise RuntimeError(f'UTF-8 boundary mismatch: {result}')
    if failures:
        raise RuntimeError('\n'.join(failures))
    print(f'PASS native catalog: {len(manifests)} collections, {total} cards; '
          '255/256-byte ASCII and UTF-8 boundary controls')


if __name__ == '__main__':
    main()
