#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""List the HP-67/97 and HP-65 card sides that have no vector art.

    python3 tools/list_text_only_cards.py          # the list and the counts
    python3 tools/list_text_only_cards.py --json   # the same rows, as JSON

A side is text only when its block in pacs/card-vector/<collection>.cards says
`source: catalog` (its labels are the catalog's, with no scan transcription) or
still carries `status: draft` (not transcribed, so not staged for the apps).
Either way the card shows text instead of a drawn card.
"""
import glob
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VECTOR = ROOT / 'pacs/card-vector'


def sides():
    for path in sorted(VECTOR.glob('*.cards')):
        collection = path.stem
        for block in re.split(r'\n(?=\[[^\]]+\]\n)', path.read_text(encoding='utf-8')):
            m = re.match(r'\[([^\]]+)\]\n', block)
            if not m:
                continue
            lines = block.splitlines()[1:]
            fields = {}
            for line in lines:
                if ':' in line and not line.startswith('#'):
                    key, value = line.split(':', 1)
                    fields.setdefault(key.strip(), value.strip())
            draft = any(line.strip() == 'status: draft' for line in lines)
            if draft or fields.get('source') == 'catalog':
                yield {'collection': collection, 'side': m.group(1), 'id': fields.get('id', ''),
                       'state': 'draft' if draft else 'catalog', 'title': fields.get('title', '')}


def main():
    rows = list(sides())
    if '--json' in sys.argv:
        print(json.dumps(rows, indent=1, ensure_ascii=False))
        return
    cards = {(r['collection'], r['id']) for r in rows}
    states = {}
    for r in rows:
        states[r['state']] = states.get(r['state'], 0) + 1
    for r in rows:
        print(f"{r['collection']:30} {r['side']:14} {r['state']:8} {r['title'][:60]}")
    print(f"\n{len(rows)} sides, {len(cards)} cards with no vector art "
          f"({', '.join(f'{k}: {v}' for k, v in sorted(states.items()))})")


if __name__ == '__main__':
    main()
