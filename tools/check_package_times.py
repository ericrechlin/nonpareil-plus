#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Audit the times of every archive in a release folder against individual git log -1 lookups.

    python3 tools/check_package_times.py dist

A file that is, byte for byte, a file of the repository must have the time of that file's own last change, whatever
the rule for its name says. The Classic pac is named as not checked for this: its published ZIPs and APK go out as
they are.

A file for which it has no rule is an error, so that no package is left out unseen. The Linux packages are named as
not checked: they are no ZIPs, and tests/test_package_linux.py checks how they get their times. It runs before
tools/sign_release.py, which puts published pacs in place of the built ones; their times are those of another commit.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import cache
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import time
import zipfile

from check_apk_signer import RELEASED_PACS
from faceplate_pac import pac_version
from faceplate_sources import tracked_inputs
from native_version import asset_names, release_version
from package_times import ROOT, PackageTimes, git
from source_policy import LIBXML_DIR, STOCK_ART_NOTICE, excluded, libxml_members


@cache
def last_change(path):
    return int(git(ROOT, '--literal-pathspecs', 'log', '-1', '--format=%ct', 'HEAD', '--', path))


def release_files(directory):
    """{path: kind} of the archives in the folder; ValueError if one is missing or has no rule here."""
    app, version = asset_names(ROOT), release_version(ROOT)
    kinds = {name: 'android' if kind == 'apk' else kind for kind, name in app.items()}
    missing = [name for name in kinds if not (directory / name).is_file()]
    kinds[app['win64'].replace('-win64.zip', '-win32.zip')] = 'win64'
    kinds[f'nonpareil-lite-{version}-all.zip'] = 'lite'
    for pac in RELEASED_PACS:   # each has its own version
        name = f'nonpareil-faceplates-{pac}-{pac_version(pac)[0]}'
        kinds.update({f'{name}.zip': pac, f'{name}.apk': pac, f'{name}-source.zip': f'{pac}-source'})
    linux = f'nonpareil-plus-{version}-x86_64.AppImage', f'nonpareil-plus_{version}_amd64.deb'
    found = sorted(path.name for path in directory.iterdir() if path.name not in ('SHA256SUMS', 'SOURCE-COMMIT'))
    for name in linux:
        if name in found:
            found.remove(name)
            print(f'NOT CHECKED here {name}: tests/test_package_linux.py checks the times of the Linux packages')
    unknown = [name for name in found if name not in kinds]
    if missing or unknown:
        raise ValueError('; '.join(f'{what}: {", ".join(names)}' for what, names in
                                   (('missing', missing), ('no rule for its times', unknown)) if names))
    return {directory / name: kinds[name] for name in found}


def pac_source_stamps(names, pac, times):
    """The times of a pac's source ZIP (faceplate_sources.package_sources), and its executable files."""
    prefix = names[0].split('/')[0] + '/'
    inputs = {prefix + name: (mode, times.epochs[name]) for mode, name in tracked_inputs(pac)}
    assert inputs.keys() <= set(names), sorted(inputs.keys() - set(names))
    newest = max(epoch for _, epoch in inputs.values())
    return ({name: inputs[name][1] if name in inputs else newest for name in names},
            {name for name, (mode, _) in inputs.items() if mode == '100755'})


def copies_with_another_time(bundle, blobs, epochs):
    """The entries whose contents are a tracked file's, but whose time is not the last change of any such file.
    blobs: {Git blob id: [paths]}."""
    wrong = []
    for entry in bundle.infolist():
        if entry.is_dir() or not entry.file_size:
            continue
        data = bundle.read(entry)
        paths = blobs.get(hashlib.sha1(b'blob %d\0' % len(data) + data).hexdigest(), ())
        if paths and entry.date_time not in {time.gmtime(epochs[path] & ~1)[:6] for path in paths}:
            wrong.append(f'{entry.filename} (a copy of {paths[0]})')
    return wrong


def check(archive, kind, times, modes, xml_source, blobs):
    with zipfile.ZipFile(archive) as bundle:
        names = [entry.filename for entry in bundle.infolist() if not entry.is_dir()]
        # Replace the batched history with individual Git queries. Keep the
        # same documented source/generator mapping as the shipping pipeline.
        executables = {'win64': {'nonpareil.exe'}, 'web': {'serve.py'}}.get(kind, set())
        if kind.endswith('-source'):
            stamps, executables = pac_source_stamps(names, kind.removesuffix('-source'), times)
        else:
            stamps = times.files(names, kind)
        expected = dict(stamps)
        # An APK has no entries for folders (release_zip.normalize_apk).
        for name, epoch in stamps.items() if archive.suffix != '.apk' else ():
            for parent in Path(name).parents:
                if parent != Path('.'):
                    key = parent.as_posix() + '/'
                    expected[key] = max(expected.get(key, epoch), epoch)
        assert sorted(expected) == sorted(bundle.namelist()), archive
        if kind == 'source':
            vendor_files = {f'nonpareil-plus/{LIBXML_DIR}/{p.relative_to(xml_source).as_posix()}': p
                            for p in libxml_members(xml_source)}
            notice = f'nonpareil-plus/{STOCK_ART_NOTICE}'
            sources = {f'nonpareil-plus/{p}' for p in modes if excluded(p) is None}
            assert set(names) == sources | vendor_files.keys() | {notice}
        for entry in bundle.infolist():
            name = entry.filename
            epoch = expected[name]
            mode = 0o40755 if entry.is_dir() else 0o100644
            if kind == 'source' and not entry.is_dir():
                if name in vendor_files:
                    if vendor_files[name].stat().st_mode & 0o111:
                        mode = 0o100755
                elif name != notice:
                    if modes[name.removeprefix('nonpareil-plus/')] == 0o100755:
                        mode = 0o100755
            if name in executables:
                mode = 0o100755
            assert entry.create_system == 3 and entry.external_attr >> 16 == mode, name
            assert entry.date_time == time.gmtime(epoch & ~1)[:6], name
            extra = entry.extra
            stamps_utc = []
            while extra:
                field, length = struct.unpack_from('<HH', extra)
                if field == 0x5455:
                    stamps_utc.append(extra[4:4 + length])
                extra = extra[4 + length:]
            assert stamps_utc == [struct.pack('<BI', 1, epoch)], name
        if kind in ('classic', 'classic-source'):
            print(f'NOT CHECKED here {archive.name}: copied files with a time other than their own')
        else:
            wrong = copies_with_another_time(bundle, blobs, times.epochs)
            assert not wrong, f'{archive.name}: copied files with a time other than their own: {", ".join(wrong)}'
        print(f'{archive.name}: verified {len(expected)} entries', flush=True)


class GitLogTimes(dict):
    """Each tracked path's own `git log -1` time, looked up in parallel up front ($HPSLOT_J
    lookups at a time, else 2); any other path is looked up when asked for."""
    def __init__(self, paths, jobs):
        # Changed-path Bloom filters make each lookup about 3x faster with the same answers
        # (they only skip commits that cannot touch the path); this writes .git only.
        subprocess.run(['git', '-C', str(ROOT), 'commit-graph', 'write', '--reachable', '--changed-paths'],
                       check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        paths = list(paths)
        with ThreadPoolExecutor(max(1, jobs)) as pool:
            super().__init__(zip(paths, pool.map(last_change.__wrapped__, paths)))

    def __getitem__(self, path):
        return super().__getitem__(path) if path in self else last_change(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--xml-source', type=Path, default=ROOT / 'build/win64/_deps/libxml2-src')
    args = parser.parse_args()
    try:
        files = release_files(args.directory)
    except ValueError as error:
        sys.exit(f'check_package_times: {args.directory}: {error}')
    modes, blobs = {}, {}
    for record in git(ROOT, 'ls-tree', '-rz', 'HEAD').split(b'\0'):
        if record:
            metadata, name = record.split(b'\t', 1)
            mode, _, blob = metadata.split()
            modes[os.fsdecode(name)] = int(mode, 8)
            blobs.setdefault(blob.decode(), []).append(os.fsdecode(name))
    times = PackageTimes(ROOT, epochs=GitLogTimes(modes, int(os.environ.get('HPSLOT_J') or 2)))
    for path, kind in files.items():
        check(path, kind, times, modes, args.xml_source, blobs)


if __name__ == '__main__':
    main()
