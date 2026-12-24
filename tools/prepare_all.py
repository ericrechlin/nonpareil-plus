#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare (or check) the calculator trees the tests read.

    python3 tools/prepare_all.py [--tools BUILD_DIR]      refresh if inputs changed
    python3 tools/prepare_all.py --check                  fail loudly when stale
    python3 tools/prepare_all.py --force                  refresh unconditionally

Many CTests read build/calculators, build/all-calculators and
build/stamp-calculators, which only tools/prepare_native.py and
tools/prepare_models.py write; a normal build used not to run them, so stale
trees failed tests in confusing ways. This script runs the three preparations
(build/calculators; build/all-calculators; build/stamp-calculators, the
HP-67/97 only) under a lock, and records a SHA-256 digest of every input in
build/prepared-inputs.sha256. The CMake target prepared-assets runs it when an
input changes, and the prepared-assets-current test (a fixture of every test)
runs --check, which names the stale input set instead of a later assertion
failing.

The input roots include the asset directories, preparation scripts and
native sources read by the generators. CMake asks for the same list with
--input-roots, watching the directories recursively for additions and removals.

android/app/src/main/assets/calculators (the Android build's copy, ignored by
git) is refreshed too whenever it exists, and its digest is recorded in
build/android-assets.sha256, so --check also fails when it is stale. A stale
copy there once hid a broken HP-35 landscape layout from every test run.

Each preparation runs with --prune (tools/prepared_tree.py): the trees are
replaced by exactly what the generators produce, so files they no longer
produce are removed (and listed) instead of lingering. The files prepared are
recorded in build/prepared-files.txt, and --check also fails, naming them,
when a tree holds a file the preparation did not make or lacks one it made.
"""
import argparse
import hashlib
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build'
DIGEST = BUILD / 'prepared-inputs.sha256'
ANDROID = ROOT / 'android/app/src/main/assets/calculators'
ANDROID_DIGEST = BUILD / 'android-assets.sha256'
FILES = BUILD / 'prepared-files.txt'
TREES = ('calculators', 'all-calculators', 'stamp-calculators', 'runtime')
SCRIPTS = ('prepare_all.py', 'runtime_layout.py', 'verify_android_assets.py', 'adaptive_only.py', 'prepare_native.py', 'prepare_models.py', 'layouts.py', 'card_pac_assets.py',
           'import_hp01.py', 'program_library.py', 'overlay_library.py', 'hp41_raw_compile.py', 'hp41_opcodes.tsv', 'hp41_xrom_names.tsv', 'prepared_tree.py')
DIRECTORIES = ('nui', 'ncd', 'roms', 'pacs', 'LICENSES')


def generator_scripts(scripts=SCRIPTS, *, exclude=()):
    """Follow local imports from the preparation scripts, including the default face generators."""
    import ast
    found, pending = set(), [name[:-3] for name in scripts if name.endswith('.py')]
    while pending:
        name = pending.pop()
        path = ROOT / 'tools' / (name + '.py')
        if name in found or name in exclude or not path.is_file():
            continue
        found.add(name)
        for node in ast.walk(ast.parse(path.read_text(encoding='utf-8'))):
            if isinstance(node, ast.Import):
                pending += [alias.name.split('.')[0] for alias in node.names]
            elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
                pending.append(node.module.split('.')[0])
    return [ROOT / 'tools' / (name + '.py') for name in sorted(found)]


def input_roots():
    """Files and recursive directories shared by the digest and the build."""
    sources = ('COPYING', 'CREDITS', 'native/hp41_ports.c', 'native/card_catalog_limits.h',
               'native/program_loader.c')
    roots = {ROOT / name for name in (*DIRECTORIES, *sources)}
    roots.update(ROOT / 'tools' / name for name in SCRIPTS)
    roots.update(generator_scripts())
    return sorted(roots)


def inputs():
    files = []
    for root in input_roots():
        if root.is_dir():
            files.extend(p for p in root.rglob('*') if p.is_file()
                         and '__pycache__' not in p.parts and p.suffix != '.pyc')
        else:
            files.append(root)
    return sorted(files)


def digest():
    files = inputs()
    h = hashlib.sha256()
    for path in files:
        h.update(str(path.relative_to(ROOT) if path.is_relative_to(ROOT) else path).encode() + b'\0')
        h.update(hashlib.sha256(path.read_bytes()).digest())
    return h.hexdigest(), len(files)


def current():
    want, count = digest()
    have = DIGEST.read_text().split()[0] if DIGEST.is_file() else None
    missing = [t for t in TREES if not (BUILD / t).is_dir()]
    return want, count, have, missing


def tree_files(android):
    """Every prepared file, as 'tree/path' lines (tools/prepared_tree.py)."""
    sys.path.insert(0, str(ROOT / 'tools'))
    from prepared_tree import files
    trees = [BUILD / t for t in TREES] + ([ANDROID] if android else [])
    return sorted(f'{tree.relative_to(ROOT).as_posix()}/{name}' for tree in trees for name in files(tree)
                  if tree != BUILD / 'runtime' or name.split('/')[0] in
                  {'models.json', 'calculators', 'faceplates', 'modules', 'cards', 'programs', 'overlays'})


def strays():
    """(files a tree has that the preparation did not make, files it made that are gone)."""
    if not FILES.is_file():
        return [], []
    recorded = set(FILES.read_text().splitlines())
    android = any(line.startswith(ANDROID.relative_to(ROOT).as_posix() + '/') for line in recorded)
    now = set(tree_files(android and ANDROID.is_dir()))
    return sorted(now - recorded), sorted(recorded - now)


def android_stale(want):
    """The Android assets copy exists and was not prepared from these inputs."""
    if not ANDROID.is_dir():
        return False
    return not ANDROID_DIGEST.is_file() or ANDROID_DIGEST.read_text().split()[0] != want


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--tools', type=Path, default=BUILD / 'native-small',
                    help='host build directory holding uasm and build_ncd')
    ap.add_argument('--check', action='store_true', help='only check; exit 1 when stale')
    ap.add_argument('--force', action='store_true', help='prepare even when up to date')
    ap.add_argument('--absent-ok', action='store_true',
                    help='with --check: pass when no prepared tree exists at all (the tests that '
                         'read them are then not registered)')
    ap.add_argument('--input-roots', action='store_true',
                    help='list the source files and recursive directories for CMake and exit')
    args = ap.parse_args()
    if args.input_roots:
        for path in input_roots():
            print(path.as_posix())
        return 0
    import fcntl
    BUILD.mkdir(exist_ok=True)
    with open(BUILD / '.prepare.lock', 'w') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)          # one preparation at a time, any build directory
        want, count, have, missing = current()
        if args.check:
            if args.absent_ok and len(missing) == len(TREES) and have is None:
                print('no prepared trees: the tests that read them are not registered')
                return 0
            android = android_stale(want)
            extra, gone = strays()
            if have == want and not missing and not android and not extra and not gone:
                print(f'prepared trees are current ({count} inputs, {want[:12]})')
                return 0
            why = (f'{", ".join("build/" + m for m in missing)} missing' if missing else
                   'never recorded' if have is None else
                   'inputs changed since the last preparation' if have != want else
                   f'{ANDROID.relative_to(ROOT)} was not prepared from the current inputs' if android else
                   f'files the preparation did not make: {", ".join(extra[:5])}'
                   + (f' and {len(extra) - 5} more' if len(extra) > 5 else '') if extra else
                   f'prepared files missing: {", ".join(gone[:5])}' + (f' and {len(gone) - 5} more' if len(gone) > 5 else ''))
            print(f'STALE prepared calculators ({why}): run `python3 tools/prepare_all.py` '
                  '(or build the prepared-assets target) before testing', file=sys.stderr)
            return 1
        android = ANDROID.is_dir()
        extra, gone = strays()
        trees_current = have == want and not missing and not extra and not gone and not args.force
        if trees_current and not android_stale(want):
            print(f'prepared trees are current ({count} inputs)')
            return 0
        # The build prepares the build/ trees before the Android assets folder exists (the release
        # order); when that copy is all that is stale, it alone is prepared.
        only_android = trees_current
        if not only_android:
            DIGEST.unlink(missing_ok=True)        # a failed run leaves the trees marked stale
        ANDROID_DIGEST.unlink(missing_ok=True)
        FILES.unlink(missing_ok=True)
        python = sys.executable
        steps = [] if only_android else [
            [python, 'tools/prepare_native.py', '--output', 'build/calculators', '--prune', '--stock-fixtures'],
            [python, 'tools/prepare_models.py', '--output', 'build/all-calculators', '--tools', str(args.tools),
             '--prune'],
            [python, 'tools/prepare_models.py', '--output', 'build/stamp-calculators', '--tools', str(args.tools),
             '--models', '67', '97', '--prune']]
        if android:
            steps.append([python, 'tools/prepare_models.py', '--output', str(ANDROID.relative_to(ROOT)),
                          '--tools', str(args.tools), '--prune'])
        for step in steps:
            print('prepare:', ' '.join(step[1:]), flush=True)
            result = subprocess.run(step, cwd=ROOT, stdout=subprocess.PIPE, text=True)
            for line in result.stdout.splitlines():   # the generators' own progress stays quiet
                if line.startswith('removed') or 'stale files removed' in line:
                    print(line)
            if result.returncode:
                print(f'preparation failed: {" ".join(step[1:])}', file=sys.stderr)
                return result.returncode
        # 0.16 step 3: the APK packs the Android copy whole, so it is
        # made adaptive-only here; the build/ trees keep the bitmap fixtures.
        sys.path.insert(0, str(ROOT / 'tools'))
        import adaptive_only
        if android and adaptive_only.SHIP_ADAPTIVE_ONLY:
            removed = adaptive_only.prune_tree(ANDROID)
            print(f'adaptive-only Android assets: {len(removed)} bitmap skin folders removed')
        if not only_android:
            from runtime_layout import stage
            stage(BUILD / 'all-calculators', BUILD / 'runtime', only=False)
        FILES.write_text(''.join(line + '\n' for line in tree_files(android)))
        if not only_android:
            DIGEST.write_text(f'{want}  {count} inputs\n')
        if android:
            ANDROID_DIGEST.write_text(f'{want}  {count} inputs\n')
        print('Android assets copy prepared; the build/ trees were current' if only_android else
              f'prepared trees refreshed ({count} inputs)' + (', with the Android assets copy' if android else ''))
    return 0


if __name__ == '__main__':
    sys.exit(main())
