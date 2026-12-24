#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the APKs of a release folder: signed so that every installed copy can be updated, and no debug build.

Android installs an update only when the installed app's key vouches for it. Up to 0.107 that was one key (OLD). Since
1.0 the APKs carry two signatures: the old key's, the only one Android 8 reads, and from Android 9 (API 28) on the
new key's with the lineage in which the old key names the new one. Rotation has to start at 28 in every release: an app
that Android 9 to 12 knows by its new key refuses an update that shows it the old one, as apksigner's default (33) does.

A pac that was published before is not signed again: its APK, its ZIP and its source ZIP have to be the published files.
A file of any other pac may not lie in the folder.
"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys

# SHA-256 of the certificates (public: they are in every APK).
OLD = 'a066203ee8cead8a193ef0e11347689559a11d257c11d5a09b59f7c6483efafd'
NEW = '06977a2f4d24bd814dc52841cdcaf2f2ccc61b71e752a6f36a93b2a1a8f62ce3'
# The API levels, and whose signature counts there: 28 to 32 read scheme v3, from 33 on v3.1 would come first.
RANGES = ((26, 27, 'old'), (28, 32, 'new'), (33, 35, 'new'))
# The pacs a release holds.
RELEASED_PACS = 'classic', 'photo'
# Those of 0.107, their APKs signed with the old key alone. All three files of each stay as they are; a changed
# pac gets a new version.
PUBLISHED_PACS = {
    'nonpareil-faceplates-classic-0.3-source.zip': '85f75614bb0bb5bb09626d4f26573c114354e97232d78608cf45293f294528fc',
    'nonpareil-faceplates-classic-0.3.apk': 'c67f4e7e3e2c98db41de21972437c5668d4e79c2b71c87bf88ea81db426d9b42',
    'nonpareil-faceplates-classic-0.3.zip': 'fd86a935fb7fa293c75beeea48678564f9be7e38e13deb8d0615421f736659db',
    'nonpareil-faceplates-photo-0.13-source.zip': '8339ceb9470f5373e31b01a04980eaace5799590b249ac7fee858c32726155a0',
    'nonpareil-faceplates-photo-0.13.apk': '7192f58d8967e2ccc8df3a83e9f3baffb5fb242d010075c94f4088cc315e09ac',
    'nonpareil-faceplates-photo-0.13.zip': 'aad0244c6a89a4ee243b2af0a4d80ee911f6f842d13b71a66370efc81ebc2df3',
}


def sha256(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def output(*command):
    """What an SDK program prints; None if it fails."""
    result = subprocess.run([str(part) for part in command], capture_output=True, text=True)
    return None if result.returncode else result.stdout


def published_before(directory):
    """The folder's files under a name that was published before."""
    return [path for path in (Path(directory) / name for name in PUBLISHED_PACS) if path.is_file()]


def not_released(directory):
    """The names of the folder's files that belong to a pac no release holds."""
    prefix = 'nonpareil-faceplates-'
    return sorted(path.name for path in Path(directory).glob(prefix + '*')
                  if not path.name.startswith(tuple(f'{prefix}{pac}-' for pac in RELEASED_PACS)))


def debuggable(apk, tools):
    """Whether it is a debug build, whose private files anybody with adb can read."""
    badging = output(tools / 'aapt2', 'dump', 'badging', apk)
    if badging is None:
        raise ValueError(f'{apk}: aapt2 cannot read it')
    return 'application-debuggable' in badging


def signers(apk, tools, low, high):
    """The certificates Android sees at these API levels; none if the APK does not verify there."""
    text = output(tools / 'apksigner', 'verify', '--print-certs', '--min-sdk-version', low, '--max-sdk-version', high, apk)
    return set(re.findall(r'certificate SHA-256 digest: ([0-9a-f]{64})', text or ''))


def lineage(apk, tools):
    """The certificates of the lineage in the APK, oldest first."""
    text = output(tools / 'apksigner', 'lineage', '--in', apk, '--print-certs')
    return re.findall(r'certificate SHA-256 digest: ([0-9a-f]{64})', text or '')


def apk_problems(apk, tools, certificates=(OLD, NEW)):
    wanted, found = dict(zip(('old', 'new'), certificates)), []
    for low, high, key in RANGES:
        seen = signers(apk, tools, low, high)
        if seen != {wanted[key]}:
            found.append(f'{apk.name}: Android API {low} to {high} sees {", ".join(sorted(seen)) or "no valid signature"}, '
                         f'not the {key} certificate alone')
    if lineage(apk, tools) != list(certificates):
        found.append(f'{apk.name}: no lineage from the old certificate to the new one')
    if debuggable(apk, tools):
        found.append(f'{apk.name}: a debug build')
    return found


def problems(directory, tools, certificates=(OLD, NEW)):
    apks = sorted(Path(directory).glob('*.apk'))
    if not apks:
        return [f'{directory}: no APK to check']
    found = [f'{file.name}: not the file that was published'
             for file in published_before(directory) if sha256(file) != PUBLISHED_PACS[file.name]]
    found += [f'{name}: not part of a release' for name in not_released(directory)]
    return found + [line for apk in apks if apk.name not in PUBLISHED_PACS
                    for line in apk_problems(apk, Path(tools), certificates)]


def add_arguments(parser):
    """The options sign_release.py has too."""
    parser.add_argument('directory', type=Path)
    parser.add_argument('--android-sdk', type=Path,
                        default=os.environ.get('ANDROID_HOME') or os.environ.get('ANDROID_SDK_ROOT'))
    parser.add_argument('--certificates', nargs=2, metavar=('OLD', 'NEW'), default=(OLD, NEW), type=str.lower,
                        help='SHA-256 of other certificates, for a trial with keys of your own')


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    add_arguments(parser)
    args = parser.parse_args()
    if args.android_sdk is None:
        parser.error('set ANDROID_HOME or pass --android-sdk')
    found = problems(args.directory, args.android_sdk / 'build-tools/35.0.0', tuple(args.certificates))
    for line in found:
        print(line, file=sys.stderr)
    if found:
        sys.exit(1)
    print(f'every APK in {args.directory} is signed for updates on Android 8 and later')


if __name__ == '__main__':
    main()
