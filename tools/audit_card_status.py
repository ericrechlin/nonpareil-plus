#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Audit the status recorded on every HP-67/97 card side against the manual.

A program card records flags 0-3, angle mode, display format and digits from
the calculator state at write time (decoding: tools/pac_collection.py
card_status). For every hp67-xml side in every collection manifest this tool
reports the recorded status, the manual's SET STATUS
(pacs/card-status-audit/expected/<collection>.json, compiled from the manuals
with page citations), and whether the published examples pass when the card
is loaded into a fresh calculator, which applies the recorded status. The
last column comes from the existing CTest --verify tests, whose commands are
read from `ctest -N -V` and run here.

usage: audit_card_status.py <build-dir> <out.json> <out.md>
"""
import json
import re
import shlex
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from pac_collection import card_status  # noqa: E402

AUDIT = ROOT / 'pacs/card-status-audit'


def manifests():
    for man in sorted(ROOT.glob('pacs/*/*manifest.xml')):
        cards = [c for c in ET.parse(man).getroot().findall('card') if c.get('kind') == 'hp67-xml']
        if cards:
            yield man, cards


def verify_tests(build):
    """Map (manifest path, card id) -> list of (test name, command) for --verify tests."""
    out = subprocess.run(['ctest', '--test-dir', str(build), '-N', '-V'], capture_output=True,
                         text=True, check=True).stdout
    tests, name = {}, None
    for line in out.splitlines():
        m = re.search(r'Test command: (.*)$', line)
        if m:
            cmd = shlex.split(m.group(1))
            if len(cmd) == 6 and cmd[1] == '--verify':
                pending = cmd
            else:
                pending = None
            continue
        m = re.match(r'\s*Test\s+#\d+: (\S+)', line)
        if m and pending:
            for card in pending[4].split(','):
                tests.setdefault((str(Path(pending[3]).resolve()), card), []).append((m.group(1), pending))
            pending = None
    return tests


def compare(recorded, expected):
    if not expected or expected.get('blank') or expected.get('unclear'):
        return 'no-manual-status'
    diffs = [k for k in ('angle', 'format', 'digits') if recorded[k] != expected[k]]
    want, got = set(expected['flags_on']), set(recorded['flags_on'])
    if want != got:
        diffs.append('flags')
    if not diffs:
        return 'match'
    if diffs == ['flags'] and got - want == {3} and not (want - got):
        return 'differs: flag 3 only'
    return 'differs: ' + ','.join(diffs)


def main():
    build, out_json, out_md = sys.argv[1:]
    tests = verify_tests(build) if build != '-' else {}  # '-': status only, no execution
    results, cache = [], {}
    for man, cards in manifests():
        collection = (man.parent.name if man.name == 'manifest.xml'
                      else f"{man.parent.name}-{man.stem.replace('-manifest', '')}")
        exp_path = AUDIT / 'expected' / f'{collection}.json'
        expected = json.loads(exp_path.read_text()) if exp_path.exists() else {}
        source = f'pacs/card-status-audit/expected/{collection}.json' if expected else None
        prog = man.parent / 'programs.json'
        if prog.exists():
            # Collections stamped with tools/pac_collection.py carry the manual status themselves.
            ids = {c.findtext('file'): c.findtext('id') for c in cards}
            for p in json.loads(prog.read_text()).get('programs', []):
                if 'status_at_load' in p and p['id'] not in expected:
                    expected[p['id']] = dict(p['status_at_load'], card_ids=[ids[f] for f in p['card_files'] if f in ids])
            source = source or (f'{prog.relative_to(ROOT)} status_at_load' if expected else None)
        alias = {}
        for key, entry in expected.items():
            for field in ('card_ids', 'manifest_ids', 'manifest_sides'):
                for a in entry.get(field) or []:
                    alias[a] = entry
        for c in cards:
            ident = c.findtext('id')
            exp = alias.get(ident) or expected.get(ident)
            m = re.match(r'^(.*)-(\d)$', ident)
            if exp is None and m:
                n = int(m.group(2))
                sibling = f'{m.group(1)}-{n - 1}' if n % 2 == 0 and n > 2 else None
                exp = expected.get(sibling) or alias.get(sibling) or expected.get(m.group(1))
            side = man.parent / c.findtext('file')
            rec = card_status(side)
            runs = []
            for name, cmd in tests.get((str(man.resolve()), ident), []):
                if name not in cache:
                    r = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
                    cache[name] = r.returncode == 0
                runs.append({'test': name, 'pass': cache[name]})
            results.append({'collection': collection, 'id': ident, 'file': str(side.relative_to(ROOT)),
                            'recorded': rec, 'expected': exp, 'expected_source': source,
                            'verdict': compare(rec, exp),
                            'fresh_load_examples': runs})
    Path(out_json).write_text(json.dumps(results, indent=1, ensure_ascii=False) + '\n')
    fmt = lambda s: (f"{s['angle']} {s['format']} {s['digits']} F{''.join(map(str, s['flags_on'])) or '-'}"
                     if s and not s.get('blank') else 'blank')
    lines = ['| collection | side | recorded | manual SET STATUS | verdict | fresh-load examples |',
             '| --- | --- | --- | --- | --- | --- |']
    for r in results:
        runs = r['fresh_load_examples']
        ex = 'not run' if not runs else f"{sum(x['pass'] for x in runs)}/{len(runs)} pass"
        cite = f" (PDF {r['expected']['status_pdf_page']})" if r['expected'] and r['expected'].get('status_pdf_page') else ''
        lines.append(f"| {r['collection']} | {r['id']} | {fmt(r['recorded'])} | {fmt(r['expected'])}{cite} | "
                     f"{r['verdict']} | {ex} |")
    Path(out_md).write_text('\n'.join(lines) + '\n')
    summary = {}
    for r in results:
        summary[r['verdict'].split(':')[0]] = summary.get(r['verdict'].split(':')[0], 0) + 1
    print(f'{len(results)} sides; {summary}')


if __name__ == '__main__':
    main()
