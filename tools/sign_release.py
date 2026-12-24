#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Sign the APKs of a release on the computer that holds the keys, and check the result.

tools/release_build.sh leaves dist/ with unsigned APKs and, on another machine, a privacy check without the private
terms. This signs the app and each new faceplate pac with the old key and the new one (tools/check_apk_signer.py says
why both), every ZIP entry keeping its contents and time; puts the published APK, ZIP and source ZIP in place of those of a
pac whose version was published before; updates SHA256SUMS; checks the signatures; and runs the privacy check with NP_PRIVACY_TERMS. It compiles nothing.

Every path can come from the environment instead: NP_OLD_KEYSTORE, NP_OLD_PASSWORD_FILE, NP_NEW_KEYSTORE,
NP_NEW_PASSWORD_FILE, NP_LINEAGE, NP_PUBLISHED_PACS. A password is only ever read by apksigner, from the first line of
its file. doc/native/release-signing.md describes the keys.
"""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from typing import NamedTuple
import zipfile

from check_apk_signer import NEW, OLD, PUBLISHED_PACS, add_arguments, not_released, problems, published_before, sha256

MAGIC = b'APK Sig Block 42'
ROTATION = 28   # Android 9; the same in every release (tools/check_apk_signer.py)


class Keys(NamedTuple):
    old: Path
    old_password: Path
    new: Path
    new_password: Path
    lineage: Path


def without_signature(data):
    """The APK without its APK Signing Block (v2 and v3 signatures); unchanged if it has none."""
    end = data.rfind(b'PK\x05\x06')
    if end < 0:
        raise ValueError('not a ZIP file')
    directory = struct.unpack_from('<I', data, end + 16)[0]
    if data[directory - 16:directory] != MAGIC:
        return data
    start = directory - struct.unpack_from('<Q', data, directory - 24)[0] - 8
    tail = bytearray(data[directory:])
    struct.pack_into('<I', tail, end - directory + 16, start)
    return data[:start] + bytes(tail)


def is_signed(data):
    return without_signature(data) != data


def sign(apk, tools, keys):
    with tempfile.TemporaryDirectory(dir=apk.parent) as tmp:
        unsigned, signed = Path(tmp) / 'unsigned.apk', Path(tmp) / 'signed.apk'
        unsigned.write_bytes(without_signature(apk.read_bytes()))
        # --append-signature: the entries keep their order, times and compression; only padding may change.
        subprocess.run([str(part) for part in (
            tools / 'apksigner', 'sign', '--append-signature', '--v1-signing-enabled', 'false',
            '--v4-signing-enabled', 'false', '--lineage', keys.lineage, '--rotation-min-sdk-version', ROTATION,
            '--ks', keys.old, '--ks-pass', f'file:{keys.old_password}',
            '--next-signer', '--ks', keys.new, '--ks-pass', f'file:{keys.new_password}',
            '--out', signed, unsigned)], check=True, stdin=subprocess.DEVNULL)
        signed.replace(apk)


def contents(package):
    with zipfile.ZipFile(package) as archive:
        return {entry.filename: (entry.file_size, entry.CRC) for entry in archive.infolist() if not entry.is_dir()}


def published_file(built, folder):
    """The published file for one that a build made again under a published version."""
    if sha256(built) == PUBLISHED_PACS[built.name]:
        return built
    published = Path(folder) / built.name if folder else None
    if published is None or not published.is_file() or sha256(published) != PUBLISHED_PACS[built.name]:
        raise ValueError(f'{built.name} was published before: give --published the folder with that file')
    # The source ZIP holds the build scripts too, which may have changed since.
    if not built.name.endswith('-source.zip') and contents(built) != contents(published):
        raise ValueError(f'{built.name} is not what was published under this version: '
                         'raise it in tools/data/faceplate-pac-versions.txt')
    return published


def put(published, path):
    if published == path:
        return
    with tempfile.TemporaryDirectory(dir=path.parent) as tmp:
        copy = Path(tmp) / path.name
        copy.write_bytes(published.read_bytes())
        copy.replace(path)


def update_checksums(directory):
    """Rewrite the lines of SHA256SUMS that name an APK or a file published before (the others are not touched here)."""
    sums = directory / 'SHA256SUMS'
    lines = []
    for line in sums.read_text().splitlines():
        digest, name = line.split(maxsplit=1)
        if name.endswith('.apk') or name in PUBLISHED_PACS:
            digest = sha256(directory / name)
        lines.append(f'{digest}  {name}\n')
    sums.write_text(''.join(lines))


def sign_release(directory, tools, keys, published=None, certificates=(OLD, NEW)):
    """Sign every APK in the folder that was not published before and update SHA256SUMS; the problems that remain."""
    strange = not_released(directory)
    if strange:
        raise ValueError(f'not part of a release, take it out of {directory}: {", ".join(strange)}')
    # All of them are looked at before anything is changed: this can stop it.
    for path, file in [(path, published_file(path, published)) for path in published_before(directory)]:
        put(file, path)
    for apk in sorted(directory.glob('*.apk')):
        if apk.name not in PUBLISHED_PACS:
            sign(apk, tools, keys)
    update_checksums(directory)
    return problems(directory, tools, certificates)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    add_arguments(parser)
    paths = {}
    for name, variable, what in (
            ('old_keystore', 'NP_OLD_KEYSTORE', 'keystore with the key of the APKs up to 0.107'),
            ('old_password_file', 'NP_OLD_PASSWORD_FILE', 'file with its password'),
            ('new_keystore', 'NP_NEW_KEYSTORE', 'keystore with the release key'),
            ('new_password_file', 'NP_NEW_PASSWORD_FILE', 'file with its password'),
            ('lineage', 'NP_LINEAGE', 'the lineage from the old key to the new one')):
        paths[name] = variable
        parser.add_argument('--' + name.replace('_', '-'), type=Path, default=os.environ.get(variable),
                            help=f'{what} (default: ${variable})')
    parser.add_argument('--published', type=Path, default=os.environ.get('NP_PUBLISHED_PACS'),
                        help='folder with the pac files published before: APK, ZIP and source ZIP (default: $NP_PUBLISHED_PACS)')
    args = parser.parse_args()
    if args.android_sdk is None:
        parser.error('set ANDROID_HOME or pass --android-sdk')
    if not os.environ.get('NP_PRIVACY_TERMS'):
        parser.error('set NP_PRIVACY_TERMS: the build machine checked without the private terms')
    for name, variable in paths.items():
        path = getattr(args, name)
        if path is None:
            parser.error(f'give --{name.replace("_", "-")} or set {variable}')
        if not Path(path).is_file():
            parser.error(f'--{name.replace("_", "-")}: no file {path}')
    keys = Keys(*(Path(getattr(args, name)).resolve() for name in paths))
    try:
        found = sign_release(args.directory, args.android_sdk / 'build-tools/35.0.0', keys, args.published,
                             tuple(args.certificates))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        what = 'apksigner failed (above)' if isinstance(error, subprocess.CalledProcessError) else error
        parser.exit(1, f'Cannot sign the release: {what}\n')
    for line in found:
        print(line, file=sys.stderr)
    if found:
        sys.exit(1)
    print(f'{args.directory}: signed with the old key and the new one, rotation from Android 9', flush=True)
    check = Path(__file__).resolve().parent / 'check_package_privacy.py'
    sys.exit(subprocess.run([sys.executable, str(check), '--require-terms', str(args.directory)]).returncode)


if __name__ == '__main__':
    main()
