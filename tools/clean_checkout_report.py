#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Summarize a tools/clean_checkout_gate.sh run into report.md / report.json.

Inputs in --out: steps.tsv, discovery.tsv, ctest-tier0-junit.xml (tests
discovered with no prepared assets) and ctest-junit.xml. --src is the
clean clone, used to audit CMake EXISTS gates and to read the commit's
tests/clean-checkout-minimum.tsv. Exit 1 if any test failed or did not run, or a
tier (or the full run) discovered fewer tests than that floor; 77 when a test of the full
run was skipped, whole or in part (tools/check_result.py); 0 otherwise (gated inputs are
reported, not fatal).
"""
import argparse
import json
import re
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path

from check_result import finish, left_out, summary

EXISTS_RE = re.compile(r'EXISTS\s+"(\$\{CMAKE_(?:CURRENT_)?SOURCE_DIR\}/[^"$]*(?:\$\{[^}]+\}[^"]*)?)"')


def tail(text, lines=25):
    return '\n'.join((text or '').strip().splitlines()[-lines:])


def junit(path):
    tests = []
    if not path.exists():
        return tests
    for case in ET.parse(path).getroot().iter('testcase'):
        status = case.get('status') or ('fail' if case.find('failure') is not None else 'run')
        out = ''.join(case.findtext(tag) or '' for tag in ('system-out', 'system-err'))
        failure = case.find('failure')
        if failure is not None:
            out = (failure.get('message') or '') + '\n' + (failure.text or '') + '\n' + out
        skipped = case.find('skipped') is not None
        tests.append({'name': case.get('name'), 'status': 'skipped' if skipped else status,
                      'time': float(case.get('time') or 0), 'output': out})
    return tests


def gates(src):
    """Literal EXISTS paths in CMakeLists.txt that are absent from the clone."""
    found = []
    lines = (src / 'CMakeLists.txt').read_text(encoding='utf-8').splitlines()
    for number, line in enumerate(lines, 1):
        for expr in EXISTS_RE.findall(line):
            rel = re.sub(r'^\$\{CMAKE_(?:CURRENT_)?SOURCE_DIR\}/', '', expr)
            if '${' in rel:
                continue  # per-model loops; covered by the asset tiers
            if (src / rel).exists():
                continue
            ignored = subprocess.run(['git', '-C', str(src), 'check-ignore', '-q', rel]).returncode == 0
            found.append({'line': number, 'path': rel, 'gitignored': ignored,
                          'prepared_tier': rel.startswith(('build/', 'android/app/src/main/assets/'))})
    return found


MINIMUM = 'tests/clean-checkout-minimum.tsv'


def minimum(src):
    """{tier: minimum test count} from the checked-out commit, {} when it has none."""
    path = Path(src) / MINIMUM
    if not path.is_file():
        return {}
    floor = {}
    for line in path.read_text(encoding='utf-8').splitlines():
        line = line.split('#', 1)[0].strip()
        if line:
            tier, value = line.split()
            floor[tier] = int(value)
    return floor


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--src', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--commit', required=True)
    ap.add_argument('--requested', default='')
    a = ap.parse_args()
    steps = [dict(zip(('step', 'rc', 'seconds'), l.split('\t'))) for l in (a.out / 'steps.tsv').read_text().splitlines() if l]
    discovery = [dict(zip(('tier', 'tests'), l.split('\t'))) for l in (a.out / 'discovery.tsv').read_text().splitlines() if l]
    tests = junit(a.out / 'ctest-junit.xml')
    tier0 = junit(a.out / 'ctest-tier0-junit.xml')
    tier0_failed = [t for t in tier0 if t['status'] not in ('run', 'skipped')]
    failed = [t for t in tests if t['status'] not in ('run', 'skipped')]
    skipped = [t for t in tests if t['status'] == 'skipped']
    partial = [t for t in tests if t['status'] == 'run' and left_out(t['output'])]
    absent = gates(a.src)
    # The committed floor: a tier that discovers fewer tests than the
    # commit's tests/clean-checkout-minimum.tsv says has lost a guarded group.
    floor = minimum(a.src)
    for d in discovery:
        d['minimum'] = floor.get(d['tier'])
    below = [d for d in discovery if d['minimum'] is not None and not (d['tests'].isdigit() and int(d['tests']) >= d['minimum'])]
    if floor.get('ctest') is not None and len(tests) < floor['ctest']:
        below.append({'tier': 'ctest (full run)', 'tests': str(len(tests)), 'minimum': floor['ctest']})
    report = {'commit': a.commit, 'requested': a.requested, 'steps': steps, 'discovery': discovery,
              'tier0_tests': len(tier0),
              'tier0_failed': [{'name': t['name'], 'status': t['status'], 'tail': tail(t['output'], 8)} for t in tier0_failed],
              'tests': len(tests), 'passed': sum(t['status'] == 'run' for t in tests),
              'failed': [{'name': t['name'], 'status': t['status'], 'tail': tail(t['output'])} for t in failed],
              'skipped': [t['name'] for t in skipped],
              'passed_with_skip_message': [{'name': t['name'], 'lines': left_out(t['output'])[:5]} for t in partial],
              'unregistered_absent_inputs': [g for g in absent if not g['prepared_tier']],
              'below_minimum': below, 'minimum_file': MINIMUM if floor else None}
    (a.out / 'report.json').write_text(json.dumps(report, indent=1) + '\n')
    md = [f"# Clean-checkout gate: `{a.commit[:12]}`" + (f" ({a.requested})" if a.requested else ''), '',
          '## Steps', '', '| Step | Exit | Seconds |', '|---|---:|---:|']
    md += [f"| {s['step']} | {s['rc']} | {s['seconds']} |" for s in steps]
    md += ['', '## CTest discovery by asset tier', '', f'Minimum: the commit\'s `{MINIMUM}`' if floor else
           f'No `{MINIMUM}` in this commit: counts are not checked.', '',
           '| Tier | Tests | Minimum |', '|---|---:|---:|']
    md += [f"| {d['tier']} | {d['tests']} | {d['minimum'] if d['minimum'] is not None else ''}"
           + (' **below**' if d in below else '') + ' |' for d in discovery]
    if below:
        md += ['', '**Fewer tests than the committed minimum**: a guarded group stopped registering '
               '(tools/prepared_inputs_guard.py map names what each prepared input guards):', '']
        md += [f"- {d['tier']}: {d['tests']} < {d['minimum']}" for d in below]
    md += ['', f"## Tier 0 (no prepared assets): {len(tier0) - len(tier0_failed)}/{len(tier0)} passed", '']
    if tier0_failed:
        md += ['These tests are registered without their inputs and fail on a clean checkout:', '']
        for t in tier0_failed:
            md += [f"- FAIL `{t['name']}` ({t['status']}): `" + ' | '.join(l.strip() for l in tail(t['output'], 3).splitlines()) + '`']
    md += ['', f"## Result: {report['passed']}/{len(tests)} passed, {len(failed)} failed or not run, {len(skipped)} skipped", '']
    for t in failed:
        md += [f"### FAIL `{t['name']}` ({t['status']})", '', '```', tail(t['output']), '```', '']
    if skipped:
        md += ['## Skipped (SKIP_RETURN_CODE)', ''] + [f"- `{n}`" for n in report['skipped']] + ['']
    md += ['## Passed but reported a skipped section', '']
    md += [f"- `{p['name']}`: " + ' / '.join(f"`{l.strip()}`" for l in p['lines']) for p in report['passed_with_skip_message']] or ['- none']
    md += ['', '## Tests not registered: CMake EXISTS input absent in the clean tree', '']
    md += [f"- CMakeLists.txt:{g['line']} `{g['path']}`" + (' (gitignored)' if g['gitignored'] else ' (not ignored, absent)')
           for g in report['unregistered_absent_inputs']] or ['- none']
    (a.out / 'report.md').write_text('\n'.join(md) + '\n')
    print('\n'.join(md))
    if failed or tier0_failed or not tests or below:
        return 1
    return finish(summary(a.out / 'ctest-junit.xml')[2], what='the clean checkout')


if __name__ == '__main__':
    raise SystemExit(main())
