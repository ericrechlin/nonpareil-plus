#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Reproduce HP65 Math2 manual transcription -> ROM keys -> card -> fresh ROM.

Arguments: build directory containing libnonpareil_core.a, HP65 KML.
Optional --manual verifies the pinned local primary PDF. No network required.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

from sanitized_core import core_flags

ROOT = Path(__file__).resolve().parents[1]
# A program folder of its own for each run: CTest runs several of these at once.
SCRATCH = tempfile.TemporaryDirectory(prefix='np-hp65-')


def run_bounded(command, *, timeout=60, **kwargs):
    """Bound each child; subprocess.run kills/reaps it before unwinding cleanup."""
    try:
        return subprocess.run(command, timeout=timeout, **kwargs)
    except subprocess.TimeoutExpired as error:
        print(f'TIMEOUT after {timeout}s: {command!r}', file=sys.stderr)
        # Normal compiler/ROM output is inherited and already visible. Captured
        # control output must be printed explicitly, including partial output.
        for label, output in [('stdout', error.stdout), ('stderr', error.stderr)]:
            if output:
                if isinstance(output, bytes):
                    output = output.decode(errors='replace')
                print(f'{label}:\n{output}', file=sys.stderr)
        raise


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def physical_keys(steps):
    digits = [82, 72, 73, 74, 62, 63, 64, 52, 53, 54]
    # f PRGM clears the fresh calculator before keying all printed instructions.
    return [31, 44] + [digits[int(t)] if int(t) < 10 else int(t)
                      for instruction in steps for t in instruction.split()]


def compile_binary(build, source, name):
    binary = Path(SCRATCH.name)/name
    run_bounded(['cc', *core_flags(build), '-Wall', '-Wextra', '-Werror', '-DNP_NATIVE', '-DHAS_DEBUGGER',
                    '-I'+str(ROOT/'src'), '-I'+str(ROOT/'native'), '-I'+str(build),
                    '-I/usr/include/libxml2', str(ROOT/'tests'/source),
                    str(build/'libnonpareil_core.a'), '-lxml2', '-lm', '-o', str(binary)], check=True)
    return binary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('kml', type=Path)
    parser.add_argument('--manual', type=Path)
    args = parser.parse_args()
    build, kml = args.build.resolve(), args.kml.resolve()
    folder = ROOT/'pacs/verification-hp65-math2'
    inventory = json.loads((folder/'inventory.json').read_text())
    assert inventory['program_count'] == 37 and inventory['listing_side_count'] == 40
    assert [p['number'] for p in inventory['programs']] == list(range(1, 38))
    assert sum(len(p['side_ids']) for p in inventory['programs']) == 40
    assert [p['number'] for p in inventory['programs'] if len(p['side_ids']) == 2] == [16, 19, 24]
    assert [page for p in inventory['programs'] for page in p['manual_listing_pages']] == list(range(70, 110))
    if args.manual:
        assert sha(args.manual) == inventory['manual_sha256']
        assert args.manual.stat().st_size == inventory['manual_bytes']
    evidence = json.loads((folder/'evidence.json').read_text())['programs']
    verified = len(evidence)
    assert [p['number'] for p in evidence] == list(range(1, verified+1))
    assert [p['id'] for p in evidence] == [f'Math2-{n:02}A' for n in range(1, verified+1)]
    assert all(i['verification_status'] == 'not-execution-verified' for i in inventory['programs'][verified:])
    side_total = sum(len(p.get('cards', [p])) for p in evidence)
    library = ROOT/'pacs/cards-hp65-math2'
    manifest = ET.parse(library/'manifest.xml').getroot()
    cards = manifest.findall('card')
    assert manifest.tag == 'library' and manifest.get('version') == '1' and len(cards) == side_total
    declarations = manifest.findall('pac')
    assert len(declarations) == 1
    assert declarations[0].get('id') == 'math2'
    assert declarations[0].get('name') == 'HP-65 Math Pac 2'
    assert {c.findtext('id') for c in cards} == {side['id'] for p in evidence for side in p.get('cards', [p])}
    assert {q.name for q in library.glob('*.prog')} == {c.findtext('file') for c in cards}
    summary = json.loads((library/'programs.json').read_text())
    assert summary['verified_program_count'] == verified and summary['verified_side_count'] == side_total
    assert summary['remaining_programs'] == list(range(verified+1, 38))
    assert {p['id'] for p in summary['programs']} == {p['id'] for p in evidence}
    writer = compile_binary(build, 'hp65_manual_card.c', 'np-hp65-manual-card')
    runner = compile_binary(build, 'hp65_pac_examples.c', 'np-hp65-math2-examples')
    assertions = 0
    # Pinned per-program export lengths and counts; extended with every admitted batch.
    lengths = [[n] for n in [81, 85, 93, 58, 90, 53, 60, 85, 83, 80, 84, 100, 99, 72, 47]] + [[97, 98], [96], [57]]
    lengths += [[74, 82], [76], [100], [62], [57], [95, 69]]
    lengths += [[n] for n in [30, 44, 35, 50, 39, 46, 43, 52, 32, 47, 40, 69, 93]]
    example_counts = [4, 2, 4, 4, 4, 2, 4, 3, 4, 4, 4, 4, 4, 4, 1, 2, 1, 2] + [2, 2, 2, 2, 2, 3] + [2, 1, 2, 1, 1, 1, 1, 1, 2, 2, 2, 2, 1]
    display_counts = [4, 2, 4, 8, 7, 8, 8, 6, 8, 7, 7, 8, 6, 6, 2, 8, 9, 2] + [2, 2, 2, 2, 2, 3] + [2, 2, 2, 1, 1, 1, 1, 1, 2, 2, 2, 2, 1]
    assert len(evidence) == len(lengths) == len(example_counts) == len(display_counts)
    examples_total = sum(example_counts)
    temporary_root = tempfile.TemporaryDirectory()
    written = {}
    # Pass 1: key every admitted side's full primary transcription through a fresh ROM and
    # capture a blank-card write. Scenarios may use another program's card (20A needs 19A1),
    # so every packaged card reference is replaced by its ROM-written capture below.
    for p, side_lengths in zip(evidence, lengths):
        n = p['number']
        item = inventory['programs'][n-1]
        for side, length, page in zip(p.get('cards', [p]), side_lengths, item['manual_listing_pages']):
            listing = json.loads((ROOT/side['listing']).read_text())
            assert listing['id'] == side['id']
            assert listing['manual_printed_page'] == page
            steps = listing['steps']
            if 'transcription' in side or 'transcription' in p:
                # Programs 19+: re-derive the listing from the hand transcription and require the
                # CODE/KEYS cross-check to stay clean.
                transcription = ROOT/(side.get('transcription') or p['transcription'])
                check = run_bounded([sys.executable, str(ROOT/'tools/hp65_listing_check.py'), str(transcription)],
                                    capture_output=True, text=True)
                assert check.returncode == 0, check.stdout
                from_text = [line.split('|')[0].strip() for line in transcription.read_text().splitlines()
                             if '|' in line and not line.startswith('#')]
                assert from_text == steps and len(listing['keys']) == 100
            keys = Path(temporary_root.name)/(side['id']+'.keys')
            exported = Path(temporary_root.name)/(side['id']+'.prog')
            keys.write_text(''.join(str(k)+'\n' for k in physical_keys(steps)))
            run_bounded([str(writer), str(kml), str(keys), str(exported)], check=True)
            assert exported.read_bytes() == (ROOT/side['card_file']).read_bytes()
            written[side['card_file']] = exported
    for p, side_lengths, example_count, display_count in zip(evidence, lengths, example_counts, display_counts):
        n = p['number']
        item = inventory['programs'][n-1]
        assert p['status'] == item['verification_status'] == 'verified-selected-published-examples'
        sides = p.get('cards', [p])
        assert len(sides) == len(side_lengths) == len(item['side_ids'])
        assert [side['id'] for side in sides] == item['side_ids']
        assert p['manual_listing_pages'] == item['manual_listing_pages']
        hashed = ['card_file', 'listing'] + (['transcription'] if n >= 19 else [])
        assert set(p['sha256']) == {p['scenario']} | {side.get(k, p.get(k)) for side in sides for k in hashed}
        for path, digest in p['sha256'].items():
            assert sha(ROOT/path) == digest, path
        script = (ROOT/p['scenario']).read_text()
        card_sequence = [s[5:] for s in script.splitlines() if s.startswith('card ')]
        if n < 19:
            expected_sequence = [side['card_file'] for side in sides] * (2 if n in (16, 18) else 1)
        else:
            expected_sequence = p['scenario_card_sequence']
            assert {side['card_file'] for side in sides} <= set(expected_sequence)
        assert card_sequence == expected_sequence
        if n == 18:
            assert script.splitlines().count('save') == script.splitlines().count('reload') == 2
        assert sum(s.startswith('expect ') for s in script.splitlines()) == p['display_assertion_count'] == display_count
        assert p['published_example_count'] == example_count
        with tempfile.TemporaryDirectory() as temporary:
            rewritten = script
            for side, length, page in zip(sides, side_lengths, item['manual_listing_pages']):
                listing = json.loads((ROOT/side['listing']).read_text())
                assert listing['id'] == side['id']
                assert listing['manual_printed_page'] == page
                assert listing['column_lengths'] == [35, 35, 30]
                steps = listing['steps']
                assert len(steps) == side['manual_step_count'] == 100
                assert steps[length:] == ['35 01']*(100-length)
                assert side['exported_step_count'] == length and side['trailing_nops_omitted'] == 100-length
                expected = f'PROG {length}\n'+'\n'.join(steps[:length])+'\n'
                assert (ROOT/side['card_file']).read_text() == expected
                card = next(c for c in cards if c.findtext('id') == side['id'])
                assert card.findtext('pac') == declarations[0].get('id')
                assert card.findtext('steps') == str(length)
                assert str((library/card.findtext('file')).relative_to(ROOT)) == side['card_file']
                assert [x.get('key') for x in card.findall('label')] == list('ABCDE')
                exported = written[side['card_file']]
            for packaged in set(card_sequence):
                rewritten = rewritten.replace(packaged, str(written[packaged]))
            scenario = Path(temporary)/'reload.examples'
            scenario.write_text(rewritten)
            # Separate process opens a fresh calculator and loads only the written cards.
            run_bounded([str(runner), str(kml), str(scenario)], cwd=ROOT, check=True)
            run_bounded([str(runner), str(kml), str(ROOT/p['scenario'])], cwd=ROOT, check=True)
            assertions += display_count*2
            if n == 1:
                # Preserve the first checkpoint's wrong-operation numerical control.
                bad = Path(temporary)/'wrong-operation.prog'
                altered = exported.read_text().splitlines()
                assert altered[4] == '61'
                altered[4] = '51'
                bad.write_text('\n'.join(altered)+'\n')
                scenario.write_text(script.replace(p['card_file'], str(bad)))
                result = run_bounded([str(runner), str(kml), str(scenario)], cwd=ROOT, capture_output=True, text=True)
                assert result.returncode == 1 and 'expected 37722.00; ROM -37274.00' in result.stderr, result.stderr
    temporary_root.cleanup()
    print(f'PASS: Math2 {verified}/37 programs, {side_total}/40 sides; {examples_total} published examples '
          f'on written/reloaded and packaged cards ({assertions} ROM assertions)')
    print('PASS: full primary transcriptions, exact ROM-written exports, original wrong-operation numerical control')


if __name__ == '__main__':
    main()
