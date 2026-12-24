#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Integrity checks for manual-derived HP-67/97 collections (no execution).

For each collection: manual hash, provenance hashes, programs.json <-> manifest
agreement, committed listings equal a fresh compile of their transcriptions,
instruction counts, and that every excluded program with unresolved steps is
still refused by the compiler. Execution is covered by separate CTests.
"""
import hashlib
import json
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import pac_transcription  # noqa: E402
import pac_collection  # noqa: E402

sha = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()


def check(directory, manuals):
    cards = ROOT / 'pacs' / directory
    meta = json.loads((cards / 'programs.json').read_text())
    prov = json.loads((cards / 'provenance.json').read_text())
    manual = ROOT / meta['manual']
    if manuals or manual.exists():      # (the scans are not in the repository: --manuals is started by hand)
        assert sha(manual) == prov['manual_sha256'], 'manual hash'
    assert sha(ROOT / 'pacs/manual-transcription/hp97-mnemonics.tsv') == prov['mnemonic_table_sha256']
    for name, digest in prov['source_hashes'].items():
        assert sha(cards / name) == digest, name
    verified = [p for p in meta['programs'] if p['status'] == 'verified-selected-published-examples']
    # A pac may also hold cards of another origin, named in programs.json "other_cards" by their file prefix (the
    # Games archive programs, tests/test_games_cards.py): they are not this collection's to check.
    other = meta.get('other_cards')
    expected = {'manifest.xml': []}
    for p in verified:
        expected.setdefault(p.get('verification_manifest', 'manifest.xml'), []).extend(p['card_files'])
    for name, card_files in expected.items():
        assert name in prov['source_hashes'], name
        manifest = [c for c in ET.parse(cards / name).getroot().findall('card')
                    if not (name == 'manifest.xml' and other and c.findtext('file').startswith(other))]
        files = [c.findtext('file') for c in manifest]
        assert sorted(files) == sorted(card_files), (name, 'manifest/programs')
        assert len(files) == len(set(files)), name
        for c in manifest:
            for label in c.findall('label'):
                assert len(label.text.encode()) < 40, (c.findtext('id'), label.text)
    for p in verified:
        if p.get('legacy'):
            # Earlier checkpoint programs keep their own integrity test and metadata.
            continue
        steps, text = pac_transcription.compile_listing(cards / f"{p['id']}.transcription")
        assert (cards / f"{p['id']}.listing").read_text() == text, f"{p['id']} listing drift"
        assert len(steps) == p['instruction_count'], p['id']
        assert len(p['card_files']) == (2 if len(steps) > 112 else 1), p['id']
        assert set(p['labels']) <= set('ABCDEabcde')
        want = p['status_at_load']
        stamped = (cards / f"{p['id']}.examples").read_text() + pac_collection.status_trailer(want)
        assert (cards / f"{p['id']}.stamp.examples").read_text() == stamped, f"{p['id']} stamp scenario"
        for n, f in enumerate(p['card_files'], 1):
            got = pac_collection.card_status(cards / f)
            assert got['side'] == n, (f, got)
            assert {k: got[k] for k in want} == want, (f, got, want)
    refused = 0
    for p in meta['programs']:
        if p['status'] == 'excluded-unresolved-listing':
            try:
                pac_transcription.compile_listing(cards / f"{p['id']}.transcription")
            except SystemExit:
                refused += 1
            else:
                raise AssertionError(f"{p['id']} is excluded but compiles")
    numbers = len({p['number'] for p in verified})
    sides = sum(len(files) for files in expected.values())
    print(f'{directory}: {numbers}/{meta["total_programs"]} programs ({len(verified)} program cards), {sides} sides, '
          f'{refused} unresolved exclusions refused: PASS')


if __name__ == '__main__':
    for d in [a for a in sys.argv[1:] if a != '--manuals']:
        check(d, '--manuals' in sys.argv)
