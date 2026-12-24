#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Losslessly unwrap a Teenix NeWe HP-67 card; does not certify execution.

The supported layout is established against ROM-written HP-97 card words.
No checksum, program instruction, or status nibble is synthesized or repaired.
"""
import argparse
import hashlib
import io
from pathlib import Path
import xml.etree.ElementTree as ET
import zipfile


def decode(data):
    lines = bytes(value ^ 0x55 for value in data).decode('ascii').splitlines()
    if len(lines) != 271 or lines[0] != 'NeWe' or lines[2] != '67':
        raise ValueError('unsupported HPP envelope')
    # Optional card artwork is inert metadata; never open or extract this path.
    if len(lines[3]) > 255:
        raise ValueError('oversized artwork reference')
    if not lines[1].isdigit() or int(lines[1]) + 9 != len(data):
        raise ValueError('HPP length mismatch')
    if not lines[4] or any(not x.isdecimal() for x in lines[5:]):
        raise ValueError('invalid title or nibble text')
    digits = [int(x) for x in lines[5:]]
    if len(digits) != 266 or any(x > 15 for x in digits):
        raise ValueError('expected 266 hexadecimal nibbles')
    words = [sum(n << (4*j) for j, n in enumerate(digits[i:i+7]))
             for i in range(0, 266, 7)]
    # Math I L02b repeats the checksum in prefix slots 1 and 2. Its 34
    # card words and all ROM-displayed instructions were independently
    # checked against a primary-manual, ROM-written oracle. Accept only
    # this observed relationship, never arbitrary nonzero prefix words.
    prefixes = ([0, 0, 0], [0, words[-1], words[-1]])
    if words[:3] not in prefixes or words[-1] != words[-2]:
        raise ValueError('unsupported prefix or mismatched duplicate checksum')
    return lines[4], words[3:37]


def xml_bytes(words):
    root = ET.Element('magcard', {'version': '1.0', 'word-size': '28',
                                 'word-count': '34', 'write-protect': '0'})
    for word in words:
        ET.SubElement(root, 'word').text = f'{word:07x}'
    ET.indent(root)
    return ET.tostring(root, encoding='utf-8', xml_declaration=True) + b'\n'


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('archive', type=Path)
    p.add_argument('member')
    p.add_argument('output', type=Path)
    p.add_argument('--sha256', required=True, help='expected archive digest')
    args = p.parse_args()
    archive = args.archive.read_bytes()
    if hashlib.sha256(archive).hexdigest() != args.sha256:
        p.error('archive SHA-256 mismatch')
    with zipfile.ZipFile(io.BytesIO(archive)) as z:
        entries = [x for x in z.infolist() if x.filename == args.member]
        if len(entries) != 1 or not args.member.endswith('.hpp') or entries[0].file_size > 4096:
            p.error('expected one bounded HPP member')
        data = z.read(entries[0])
    title, words = decode(data)
    payload = xml_bytes(words)
    # Exclusive creation: existing data is never overwritten or rolled back.
    with args.output.open('xb') as f:
        f.write(payload)
    print(f'{title}: {hashlib.sha256(data).hexdigest()} -> {hashlib.sha256(payload).hexdigest()}')
    print('Converted source words only; execution has not been certified.')


if __name__ == '__main__':
    main()
