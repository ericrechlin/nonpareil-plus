#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Card names as printed on the cards.

Each card side in the pac manifests gets a <name>: the card's own printed name
for side 1 ("BD1-04A") and the same with the side number for the others
("BD1-04A-2"). Every frontend shows that name (np_card_display_name), so the
library list and the card heading agree on Windows, the web and Android.

The printed name is the card ID HP printed on the card, derived as the card-art
corpus derives it to find each card's scan (tools/card_art_corpus.py:
catalog_key and PRINTED_FORMAT, checked against the scans' printed IDs). Sides
of one printed card are numbered in manifest order; a card printed alone keeps
its name without a number.

    card_names.py --write     insert or update <name> after each card's <id>
    card_names.py --check     fail when any manifest's names are missing or stale
"""
import collections
import functools
import json
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import card_art_corpus as corpus  # noqa: E402


def printed_name(manual, key):
    program, letter, card = key
    return corpus.PRINTED_FORMAT[manual].format(p=program, l=letter or '', c=str(card) if card else '')


@functools.cache
def other_cards(collection):
    path = ROOT / 'pacs' / collection / 'programs.json'
    return json.loads(path.read_text(encoding='utf-8')).get('other_cards') if path.is_file() else None


def names():
    """{(collection, card id): name} for every card side in the pac manifests."""
    groups = collections.OrderedDict()
    for side in corpus.catalog_sides():
        if not side['key']:
            raise SystemExit(f"{side['collection']} {side['id']}: no printed card ID")
        # A corrected transcription is an alternative to the same printed side.
        revision = side['id'].endswith('-corrected')
        # A pac holding cards of two origins (programs.json "other_cards": the archive's cards beside the
        # manual-listing cards) may hold the same printed card from each: each copy numbers its own sides.
        other = other_cards(side['collection'])
        origin = bool(other) and side['file'].startswith(other)
        group = (side['collection'], printed_name(side['manual'], side['key']), revision, origin)
        groups.setdefault(group, []).append(side)
    out = {}
    for (collection, printed, _revision, _origin), sides in groups.items():
        for n, side in enumerate(sides, 1):
            out[(collection, side['id'])] = printed if n == 1 else f'{printed}-{n}'
    return out


def escape(text):
    return text.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')


def main(mode):
    expected = names()
    stale = []
    manifests = sorted((ROOT / 'pacs').glob('cards-*/manifest.xml'))
    for manifest in manifests:
        collection = manifest.parent.name
        if collection not in corpus.COLLECTION_MANUALS:
            continue      # e.g. the Users' Library Solutions cards (cards-hp67-97-ul-<book>): hand-label cards print no ID
        text = manifest.read_text(encoding='utf-8')
        cards = ET.fromstring(text.encode()).findall('card')
        for card in cards:
            cid = card.findtext('id')
            want = expected[(collection, cid)]
            if card.findtext('name') != want:
                stale.append(f'{collection} {cid}: {card.findtext("name")!r} -> {want!r}')
            if mode == '--write':
                id_tag = f'<id>{escape(cid)}</id>'
                if text.count(id_tag) != 1:
                    raise SystemExit(f'{manifest}: {id_tag} is not unique')
                text = re.sub(re.escape(id_tag) + r'(<name>[^<]*</name>)?',
                              lambda _: f'{id_tag}<name>{escape(want)}</name>', text, count=1)
        if mode == '--write':
            manifest.write_text(text, encoding='utf-8')
    if mode == '--check':
        for line in stale[:20]:
            print('STALE', line)
        print(f'{len(expected)} card sides in {len(manifests)} manifests; {len(stale)} names missing or stale')
        return 1 if stale else 0
    print(f'{len(expected)} card sides in {len(manifests)} manifests; {len(stale)} names written')
    return 0


if __name__ == '__main__':
    if len(sys.argv) != 2 or sys.argv[1] not in ('--write', '--check'):
        raise SystemExit(__doc__)
    sys.exit(main(sys.argv[1]))
