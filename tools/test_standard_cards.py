#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pin Standard source bytes and all card words; runtime is separate CTest cases."""
import hashlib
import json
from pathlib import Path
import xml.etree.ElementTree as ET
import zipfile
from import_teenix_card import decode, xml_bytes

root = Path(__file__).resolve().parents[1]
cards = root / 'pacs/cards-hp67-97-standard'
source = root / 'pacs/sources/teenix'
audit = json.loads((cards / 'archive-conversion.json').read_text())
archive = source / audit['archive']
digest = hashlib.sha256(archive.read_bytes()).hexdigest()
inventory = json.loads((source / 'inventory.json').read_text())
assert digest == audit['sha256'] == next(x['sha256'] for x in inventory if x['archive_name'] == 'HP-67 Standard Pac.zip')
with zipfile.ZipFile(archive) as z:
    for record in audit['sides']:
        data = z.read(record['member'])
        assert hashlib.sha256(data).hexdigest() == record['member_sha256']
        title, words = decode(data)
        payload = (cards / record['file']).read_bytes()
        assert hashlib.sha256(payload).hexdigest() == record['xml_sha256']
        assert xml_bytes(words) == payload  # Integrity only; not execution proof.
        assert words == [int(x.text, 16) for x in ET.fromstring(payload)]
    original = z.read(audit['sides'][0]['member'])
    lines = bytes(x ^ 85 for x in original).decode('ascii').splitlines()
    assert lines[3].endswith('.bmp')
    def envelope(changed):
        # Recompute textual byte length for intentional envelope variants.
        for _ in range(10):
            text = '\r\n'.join(changed) + '\r\n'
            length = str(len(text) - 9)
            if changed[1] == length:
                return bytes(x ^ 85 for x in text.encode('ascii'))
            changed[1] = length
        raise AssertionError('length did not converge')
    changed = lines.copy(); changed[3] = '../../nonexistent-artwork.bmp'
    assert decode(envelope(changed))[1] == decode(original)[1]
    changed = lines.copy(); changed[3] = ''
    assert decode(envelope(changed))[1] == decode(original)[1]
    for index, value in [(2, '65'), (3, 'x' * 256), (5, '106')]:
        changed = lines.copy(); changed[index] = value
        try:
            decode(envelope(changed))
        except ValueError:
            pass
        else:
            raise AssertionError('unsupported envelope accepted')
print('Standard archive/member/output pins,34-word equality, artwork metadata and model65 rejection: PASS')
