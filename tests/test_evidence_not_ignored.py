#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Release evidence must never be swallowed by .gitignore.

The repository ignores every directory named `build`, which silently dropped
doc/native/evidence/release-0.13/build/ from the 0.13 validation commit. This
checks the ignore rules themselves (git check-ignore --no-index), so it holds
for paths that do not exist yet:
- evidence paths, including build/ directories at any depth, are not ignored;
- no tracked evidence file matches an ignore rule;
- ordinary build output (top-level build/, Android build/) stays ignored.
Skips (exit 77) outside a git checkout, e.g. in the source ZIP.
"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def git(*args, data=None):
    return subprocess.run(['git', '-C', str(ROOT), *args], input=data, capture_output=True)


def ignored(paths):
    """Paths that an ignore rule matches (git check-ignore exits 1 when none do)."""
    result = git('check-ignore', '--no-index', '-z', '--stdin', data=b'\0'.join(p.encode() for p in paths) + b'\0')
    if result.returncode not in (0, 1):
        raise SystemExit('git check-ignore failed: ' + result.stderr.decode())
    return [p for p in result.stdout.decode().split('\0') if p]


def main():
    try:
        inside = git('rev-parse', '--is-inside-work-tree')
    except OSError:
        inside = None
    if inside is None or inside.returncode != 0 or inside.stdout.strip() != b'true':
        print('SKIP: not a git checkout')
        return 77
    failures = []
    evidence = 'doc/native/evidence/'
    must_keep = [evidence + p for p in (
        'release-9.99/build/build.py', 'release-9.99/build/build-driver.log',
        'release-9.99/build/', 'release-9.99/android/build/helper.sha256',
        'release-9.99/windows/build/sub/build/steps.json', 'release-9.99/build-record/card-art.log',
        'release-9.99/web/upgrade.log', 'release-9.99/native/ctest.log')]
    for path in ignored(must_keep):
        failures.append('evidence path ignored: ' + path)
    tracked = git('ls-files', '-z', evidence).stdout.decode().split('\0')
    tracked = [p for p in tracked if p]
    if not tracked:
        failures.append('no tracked evidence found under ' + evidence)
    for path in ignored(tracked):
        failures.append('tracked evidence matches an ignore rule: ' + path)
    must_ignore = ['build/CMakeCache.txt', 'build/native-small/', 'android/app/build/outputs/app.apk',
                   'android/build/tmp/x', 'dist/nonpareil-plus-9.99-win64.zip']
    for path in sorted(set(must_ignore) - set(ignored(must_ignore))):
        failures.append('build output no longer ignored: ' + path)
    for failure in failures:
        print('FAIL ' + failure)
    if failures:
        return 1
    print(f'PASS evidence not ignored ({len(must_keep)} probe paths, {len(tracked)} tracked files); '
          f'{len(must_ignore)} build-output paths still ignored')
    return 0


if __name__ == '__main__':
    sys.exit(main())
