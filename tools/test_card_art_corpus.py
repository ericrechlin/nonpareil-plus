#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Checks for the original card-art corpus (pacs/card-art).

Offline (always): the inventory covers every shipped catalog side exactly once;
every side with status 'art' has both sidecars and no other side has any; each
.art.xml names its card, a pinned manual and integer provenance; each
.art-anchors.xml is bound to the current card bytes, carries the inventory's
printed ID, a complete normal row (and a complete shifted row when present),
non-overlapping crops with ink and anchors inside them. A tampered card binding
is rejected (negative control).

The sidecars are measuring data for tools/card_vector.py; the scans are not packaged.

usage: test_card_art_corpus.py
"""
import hashlib
import json
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import card_art_corpus as corpus  # noqa: E402
from source_policy import STOCK_ART_NOTICE  # noqa: E402

CORPUS = ROOT / 'pacs/card-art'


def check_anchors(path, card_bytes, printed):
    root = ET.parse(path).getroot()
    assert root.tag == 'card-art-anchors' and root.get('version') == '1', path
    assert root.get('card-sha256') == hashlib.sha256(card_bytes).hexdigest(), f'{path}: card binding'
    assert root.get('printed-id') == printed, f'{path}: printed ID {root.get("printed-id")!r} != {printed!r}'
    rows = {}
    crops = []
    for r in root:
        rows.setdefault(r.get('row'), []).append(r.get('key'))
        if r.get('blank') == 'true':
            assert not len(r) and 'x' not in r.attrib, path
            continue
        x, y, w, h = (int(r.get(k)) for k in 'xywh')
        a2 = int(r.get('anchor-x2'))
        assert w > 0 and h > 0 and 2 * x < a2 < 2 * (x + w), f'{path}: anchor outside crop'
        assert 1 <= len(r) <= 4, f'{path}: ink lines'
        for ink in r:
            ix, iy, iw, ih = (int(ink.get(k)) for k in 'xywh')
            assert iw > 0 and ih > 0 and ix >= x and iy >= y and ix + iw <= x + w and iy + ih <= y + h, path
        for o in crops:
            assert not (min(x + w, o[0] + o[2]) > max(x, o[0]) and min(y + h, o[1] + o[3]) > max(y, o[1])), \
                f'{path}: overlapping regions'
        crops.append((x, y, w, h))
    assert rows.get('normal') == list('ABCDE'), f'{path}: normal row'
    assert set(rows) <= {'normal', 'shifted'} and rows.get('shifted', list('ABCDE')) == list('ABCDE'), path
    return len(crops)


def check_hand_located(inv):
    """pacs/card-art/hand-located.json is applied by `generate`: the inventory holds exactly what it
    names, and applying it to an inventory without those records reproduces the inventory."""
    import copy
    hand = corpus.hand_located()
    assert hand['sides'] and hand['manuals'], 'hand-located.json is empty'
    sides = {(s['collection'], s['id']): s for s in inv['sides']}
    for over in hand['sides']:
        side = sides[over['collection'], over['id']]
        assert all(side.get(k) == v for k, v in over.items()), f'{over["id"]}: differs from hand-located.json'
        assert side['status'] != 'art', f'{over["id"]}: a hand-located side has no scan sidecars'
    for name, over in hand['manuals'].items():
        have = {c['name']: c for c in inv['manuals'][name]['card_images']}
        assert all(have[c['name']] == c for c in over['card_images']), f'{name}: card images differ from hand-located.json'
        assert not any(f['page'] in over.get('drop_detection_failures', []) for f in inv['manuals'][name]['detection_failures'])
    # Round trip: strip what the file adds, apply it, expect the inventory.
    manuals = copy.deepcopy(inv['manuals'])
    for name, over in hand['manuals'].items():
        if over.get('new'):
            del manuals[name]
            continue
        added = {c['name'] for c in over['card_images']}
        manuals[name]['card_images'] = [c for c in manuals[name]['card_images'] if c['name'] not in added]
        manuals[name]['detection_failures'] += [{'name': 'x', 'page': pg} for pg in over.get('drop_detection_failures', [])]
    again = corpus.apply_hand_located_manuals(manuals)
    assert json.dumps(again, sort_keys=False) == json.dumps(inv['manuals'], sort_keys=False), 'hand-located manuals do not round-trip'
    order = ('collection', 'id', 'file', 'title', 'manual', 'status', 'reason', 'image', 'page', 'printed_id', 'title_similarity', 'notes')
    stripped = []
    for s in copy.deepcopy(inv['sides']):
        if (s['collection'], s['id']) in {(o['collection'], o['id']) for o in hand['sides']}:
            s = {k: s[k] for k in ('collection', 'id', 'file', 'title')} | {'manual': '65-ee1', 'status': 'no-image', 'reason': 'stripped'}
        stripped.append(s)
    out = [{k: s[k] for k in order if s.get(k) is not None} for s in corpus.apply_hand_located_sides(stripped)]
    assert out == inv['sides'], 'hand-located sides do not round-trip'


def main():
    inv = json.loads((CORPUS / 'inventory.json').read_text())
    catalog = {(s['collection'], s['file']) for s in corpus.catalog_sides()}
    listed = [(s['collection'], s['file']) for s in inv['sides']]
    assert len(listed) == len(set(listed)) and set(listed) == catalog, 'inventory must cover every shipped side once'
    pinned = {v[2] for v in corpus.manual_sources().values()}
    art = 0
    blank_cards = 0
    for s in inv['sides']:
        a = CORPUS / s['collection'] / (s['file'] + '.art.xml')
        b = CORPUS / s['collection'] / (s['file'] + '.art-anchors.xml')
        if s['status'] != 'art':
            assert not a.exists() and not b.exists(), f'{a}: sidecar for a side without usable art'
            assert s.get('reason'), f'{s["id"]}: status {s["status"]} needs a reason'
            continue
        art += 1
        root = ET.parse(a).getroot()
        assert root.get('card-file') == s['file'] and root.get('source-sha256') in pinned, a
        assert int(root.get('page')) == s['page'] and re.fullmatch(r'-?\d+', root.get('deskew-millidegrees')), a
        assert root.get('invert') == ('true' if s['collection'].startswith('cards-hp65') else 'false'), a
        card = (ROOT / 'pacs' / s['collection'] / s['file']).read_bytes()
        if not check_anchors(b, card, s['printed_id']):
            blank_cards += 1          # the card prints no key labels (title only)
    # Negative control: a binding to other card bytes is rejected.
    s = next(s for s in inv['sides'] if s['status'] == 'art')
    try:
        check_anchors(CORPUS / s['collection'] / (s['file'] + '.art-anchors.xml'), b'not this card', s['printed_id'])
    except AssertionError:
        pass
    else:
        raise AssertionError('negative control: wrong card bytes accepted')
    stray = {p.name for p in CORPUS.glob('*/*')} - {f'{s["file"]}{x}' for s in inv['sides'] if s['status'] == 'art'
                                                    for x in ('.art.xml', '.art-anchors.xml')}
    assert not stray, f'unlisted corpus files: {sorted(stray)[:5]}'
    check_hand_located(inv)
    counts = {k: sum(1 for s in inv['sides'] if s['status'] == k) for k in ('art', 'image-unusable', 'image-supplied', 'image-located', 'no-image')}
    print(f'PASS offline: {len(listed)} shipped sides; {counts} ({blank_cards} art sides print no key labels); '
          'sidecars bound to current card bytes; '
          'negative control rejected')


if __name__ == '__main__':
    main()
