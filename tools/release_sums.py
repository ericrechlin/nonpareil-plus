#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write SHA256SUMS and SOURCE-COMMIT for a folder of release files.

    python3 tools/release_sums.py dist

SHA256SUMS lists every other file in the folder, sorted by name; SOURCE-COMMIT holds the commit they were built from
(HEAD, which must have no uncommitted changes). A file that is no release file, and a SOURCE-COMMIT that names another
commit, stop it: the folder would mix two builds. tools/release_build.sh and tools/linux_packages.sh run this last.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys

from check_apk_signer import not_released
from sign_release import is_signed

ROOT = Path(__file__).resolve().parents[1]
OWN = ('SHA256SUMS', 'SOURCE-COMMIT')
KINDS = {'.zip', '.apk', '.deb', '.AppImage'}


def git(root, *args):
    return subprocess.run(['git', '-C', str(root), *args], check=True, capture_output=True, text=True).stdout.strip()


def write(folder, root=ROOT):
    """Write both files; the names listed."""
    names = sorted(path.name for path in folder.iterdir() if path.name not in OWN)
    strange = [name for name in names if Path(name).suffix not in KINDS or not (folder / name).is_file()]
    strange += [name for name in not_released(folder) if name not in strange]
    if strange:
        raise ValueError(f'{folder}: not a release file: {", ".join(strange)}')
    if not names:
        raise ValueError(f'{folder}: no release files')
    if git(root, 'status', '--porcelain', '--untracked-files=no'):
        raise ValueError('the checkout has changes: no commit names what was built')
    commit = git(root, 'rev-parse', 'HEAD')
    source = folder / 'SOURCE-COMMIT'
    if source.is_file() and source.read_text().strip() != commit:
        raise ValueError(f'{folder} holds files built from {source.read_text().strip()}, and this is {commit}')
    lines = []
    for name in names:
        with (folder / name).open('rb') as stream:
            lines.append(f'{hashlib.file_digest(stream, "sha256").hexdigest()}  {name}\n')
    (folder / 'SHA256SUMS').write_text(''.join(lines))
    source.write_text(commit + '\n')
    return names


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('folder', type=Path)
    folder = parser.parse_args().folder
    try:
        names = write(folder)
    except ValueError as error:
        print(f'release_sums: {error}', file=sys.stderr)
        return 1
    print(f'SHA256SUMS lists {len(names)} files.')
    unsigned = [name for name in names if name.endswith('.apk') and not is_signed((folder / name).read_bytes())]
    if unsigned:
        print(f'NOT SIGNED YET (tools/sign_release.py): {", ".join(unsigned)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
