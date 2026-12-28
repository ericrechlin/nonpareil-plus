#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Publish dist/nonpareil-plus.dmg on the GitHub release after the existing tests.

    python3 tools/macos_deploy.py              # make check, Qt tests, DMG, gh release upload
    python3 tools/macos_deploy.py --check-only # the gate alone

A skipped test is not a pass of this gate. Any failed or incomplete check stops deploy.
The upload goes to the GitHub release tagged with v followed by VERSION's name. This command does
not create that release.
"""
import argparse
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from native_version import version_pair  # noqa: E402

DMG = ROOT / 'dist' / 'nonpareil-plus.dmg'
QT_BUILD = ROOT / 'build' / 'qt-macos'


def run(command, **kwargs):
    return subprocess.run(command, cwd=ROOT, **kwargs)


def gate_check(runner=run):
    """Run make check. Return 0 when deploy may continue."""
    result = runner(['make', 'check'], capture_output=True, text=True)
    sys.stdout.write(result.stdout or '')
    sys.stderr.write(result.stderr or '')
    if result.returncode:
        print('macos_deploy: make check failed', file=sys.stderr)
        return 1
    return 0


def gate_qt(runner=run):
    if not (QT_BUILD / 'CTestTestfile.cmake').is_file():
        built = runner(['make'], capture_output=True, text=True)
        sys.stdout.write(built.stdout or '')
        sys.stderr.write(built.stderr or '')
        if built.returncode:
            print('macos_deploy: make failed; Qt tests did not run', file=sys.stderr)
            return 1
    result = runner(
        ['ctest', '--test-dir', str(QT_BUILD), '-R', '^qt-', '--output-on-failure'],
        capture_output=True, text=True)
    sys.stdout.write(result.stdout or '')
    sys.stderr.write(result.stderr or '')
    if result.returncode:
        print('macos_deploy: Qt tests failed', file=sys.stderr)
        return 1
    return 0


def publish(dmg=DMG, runner=run):
    dmg = Path(dmg)
    if not dmg.is_file():
        print(f'macos_deploy: {dmg} is missing', file=sys.stderr)
        return 1
    name, _code = version_pair()
    uploaded = runner(['gh', 'release', 'upload', 'v' + name, str(dmg), '--clobber'])
    return uploaded.returncode


def deploy(runner=run, packager=None):
    if gate_check(runner) or gate_qt(runner):
        return 1
    if packager is None:
        packed = runner(['tools/macos_packages.sh'])
        if packed.returncode:
            return packed.returncode
    else:
        packager()
    return publish(runner=runner)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check-only', action='store_true')
    args = parser.parse_args()
    if args.check_only:
        sys.exit(gate_check() or gate_qt())
    sys.exit(deploy())


if __name__ == '__main__':
    main()
