#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Card credits must not present transcribers as authors or copyright holders.

The application pac programs are Hewlett-Packard's; Teenix
and Greendyk transcribed them. The card library shows each collection's pac
names, <source> and every card's <provenance>, so none of those may carry a
copyright notice ("(c)", "©", "copyright") or name a pac as a transcriber's
("(Teenix source)"). Host-only; reads pacs/*/manifest.xml.
"""
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CLAIM = re.compile(r'\(c\)|©|copyright', re.I)
TRANSCRIBERS = re.compile(r'teenix|gree+ndyk', re.I)


def main():
    failures, checked = [], 0
    for manifest in sorted((ROOT / 'pacs').glob('*/manifest.xml')):
        root = ET.parse(manifest).getroot()
        texts = [('pac name', p.get('name', '')) for p in root.iter('pac') if p.get('name')]
        texts += [('source', s.text or '') for s in root.iter('source')]
        texts += [('provenance', p.text or '') for p in root.iter('provenance')]
        for kind, text in texts:
            checked += 1
            if CLAIM.search(text) and TRANSCRIBERS.search(text):
                failures.append(f'{manifest.relative_to(ROOT)} {kind}: {text}')
            if kind == 'pac name' and re.search(r'\((teenix|gree+ndyk)[^)]*source\)', text, re.I):
                failures.append(f'{manifest.relative_to(ROOT)} pac name credits the transcriber as the source: {text}')
    for failure in failures:
        print('FAIL ' + failure)
    if not checked:
        print('FAIL no pac manifests found')
        return 1
    print(f'{"FAIL" if failures else "PASS"} pac credits: {checked} names/sources/provenances checked, {len(failures)} transcriber copyright claims')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
