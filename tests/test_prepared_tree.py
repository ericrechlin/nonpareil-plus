#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepared trees lose files the generators no longer make (tools/prepared_tree.py).

A stale build/all-calculators/65/prgm.png from 11/14 still in place days
later: the preparation scripts never deleted anything, and card-visual-staging
failed on it. This test works in a temporary directory, never in the real
prepared trees (other tests read those while it runs):

1. tools/prepare_native.py --prune: a stray file in a model folder and a
   stray model folder are removed and listed; every prepared file is
   byte-for-byte what it was.
2. Without --prune nothing is deleted.
3. A failed --prune preparation leaves the old tree as it was (stray included)
   and no staging directory behind.
4. tools/prepare_all.py --check's stray detection: against the recorded file
   list it names a file the preparation did not make and one that went
   missing (prepared-assets-current, the fixture of every test, runs it).
"""
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
failures = []


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        failures.append(what)


def hashes(root):
    return {p.relative_to(root).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in root.rglob('*') if p.is_file()}


def native(out, *extra):
    return subprocess.run([sys.executable, str(ROOT / 'tools/prepare_native.py'), '--output', str(out), *extra],
                          cwd=ROOT, capture_output=True, text=True)


def check_ninja_inputs(build, files):
    # Check the actual stamp edge, including files below the recursive
    # roots. A file missing here is hashed by --check but cannot trigger
    # a rebuild. Query Ninja only when CMake manages asset preparation.
    cache = {}
    for line in (build / 'CMakeCache.txt').read_text().splitlines():
        if line.startswith(('CMAKE_MAKE_PROGRAM:', 'CMAKE_GENERATOR:', 'NP_PREPARE_ASSETS:')):
            cache[line.split(':', 1)[0]] = line.split('=', 1)[1]
    if cache.get('CMAKE_GENERATOR') != 'Ninja' or cache.get('NP_PREPARE_ASSETS') != 'ON':
        return
    query = subprocess.check_output([cache['CMAKE_MAKE_PROGRAM'], '-t', 'query', 'prepared-assets.stamp'],
                                    cwd=build, text=True)
    lines = query.partition('\n  outputs:')[0].splitlines()
    inputs = {Path(os.path.normpath(build / line.strip())) for line in lines if line.startswith('    ')}
    missing = sorted(str(p.relative_to(ROOT)) for p in files if p not in inputs)
    check(not missing, f'Ninja tracks all {len(files)} preparation inputs (missing {missing})')


if len(sys.argv) == 2:
    # Late registrations used to miss the fixture and the area labels.
    catalog = json.loads(subprocess.check_output(
        ['ctest', '--test-dir', sys.argv[1], '--show-only=json-v1']))
    missing = []
    for test in catalog['tests']:
        props = {p['name']: p['value'] for p in test['properties']}
        if test['name'] == 'prepared-assets-current':
            continue
        if not props.get('LABELS') or 'prepared-assets' not in props.get('FIXTURES_REQUIRED', []):
            missing.append(test['name'])
    check(not missing, f'all tests have an area label and prepared-assets fixture (missing {missing})')


with tempfile.TemporaryDirectory() as temp:
    temp = Path(temp)
    tree = temp / 'calculators'
    r = native(tree, '--prune')
    check(r.returncode == 0 and (tree / '15c/15c.kml').is_file(), 'prepare_native --prune makes a tree')
    before = hashes(tree)
    (tree / '15c/prgm.png').write_bytes(b'stray')
    (tree / '99x').mkdir()
    (tree / '99x/99x.kml').write_text('stray model\n')
    r = native(tree, '--prune')
    check(r.returncode == 0, 'prepare_native --prune again')
    check(not (tree / '15c/prgm.png').exists() and not (tree / '99x').exists(), 'stray file and folder removed')
    check('removed stale file: calculators/15c/prgm.png' in r.stdout and
          'removed stale file: calculators/99x/99x.kml' in r.stdout, 'both listed as removed')
    check(hashes(tree) == before, 'every prepared file unchanged')
    check(not (temp / '.calculators.staging').exists() and not (temp / '.calculators.old').exists(),
          'no staging or old tree left')

    (tree / '15c/prgm.png').write_bytes(b'stray')
    r = native(tree)
    check(r.returncode == 0 and (tree / '15c/prgm.png').exists(), 'without --prune nothing is deleted')

    r = native(tree, '--prune', '--models', '15c', 'nosuchmodel')
    check(r.returncode != 0, 'a failing --prune preparation fails')
    check((tree / '15c/prgm.png').exists() and hashes(tree).keys() == set(before) | {'15c/prgm.png'},
          'after a failure the old tree is as it was')
    check(not (temp / '.calculators.staging').exists(), 'after a failure no staging directory is left')

    # Staging reads these directly or through imported generators. They
    # must invalidate the prepared trees even when no artwork changed.
    import prepare_all
    required = {'native/hp41_ports.c', 'native/card_catalog_limits.h', 'native/program_loader.c',
                'tools/overlay_library.py', 'tools/hp75_roms.py'}
    inputs = prepare_all.inputs()
    if len(sys.argv) == 2:
        check_ninja_inputs(Path(sys.argv[1]).resolve(), inputs)
    missing = required - {p.relative_to(ROOT).as_posix() for p in inputs}
    check(not missing, f'preparation tracks the generator inputs (missing {sorted(missing)})')
    result = subprocess.run([sys.executable, str(ROOT / 'tools/prepare_all.py'), '--input-roots'],
                            cwd=temp, capture_output=True, text=True)
    roots = {Path(line) for line in result.stdout.splitlines()}
    check(result.returncode == 0 and {ROOT / name for name in required} <= roots,
          'CMake receives the same generator inputs when configured outside the source tree')

    # prepare_all's stray detection, on a throwaway layout.
    fake = temp / 'repo'
    prepare_all.ROOT, prepare_all.BUILD = fake, fake / 'build'
    prepare_all.ANDROID = fake / 'android/app/src/main/assets/calculators'
    prepare_all.FILES = prepare_all.BUILD / 'prepared-files.txt'
    for name in prepare_all.TREES:
        (prepare_all.BUILD / name / '65').mkdir(parents=True)
        (prepare_all.BUILD / name / '65' / '65.kml').write_text('prepared\n')
    prepare_all.FILES.write_text(''.join(line + '\n' for line in prepare_all.tree_files(False)))
    check(prepare_all.strays() == ([], []), 'recorded trees: no strays')
    (prepare_all.BUILD / 'all-calculators/65/prgm.png').write_bytes(b'stray')
    (prepare_all.BUILD / 'stamp-calculators/65/65.kml').unlink()
    extra, gone = prepare_all.strays()
    check(extra == ['build/all-calculators/65/prgm.png'], f'stray reported: {extra}')
    check(gone == ['build/stamp-calculators/65/65.kml'], f'missing file reported: {gone}')

if failures:
    sys.exit(f'FAIL: {len(failures)} checks')
print('PASS prepared trees: stale files removed and listed with --prune, kept without it, '
      'old tree kept on failure, strays reported by prepare_all --check')
