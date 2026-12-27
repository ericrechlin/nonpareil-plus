#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Package already-built native preview artifacts; does not publish anything."""
from pathlib import Path
import re
import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import os
import tempfile
from release_notices import app_notices, check_libxml, source_notices, verify_archive
from release_zip import normalize_apk, write_zip
import zipfile
import core_photos
from verify_android_assets import validate_assets
from card_pac_assets import validate as validate_card_pacs
from program_library import validate as validate_program_library
from overlay_library import validate as validate_overlays
from runtime_layout import runtime_files
from check_apk_signer import debuggable
from native_version import asset_names
from source_policy import (LIBXML_DIR, STOCK_ART_NOTICE, STOCK_ART_NOTICE_TEXT, libxml_members,
                           libxml_source, source_members)
from check_version import problems as version_problems

ROOT = Path(__file__).resolve().parents[1]
USER_DOCUMENTS = 'doc/package'


def user_documents(source):
    """{archive name: source path} of the README and the guides it links to, for the Windows and Linux packages. The
    folder is laid out as in the package, so a link that works in the source works there."""
    folder = Path(source) / USER_DOCUMENTS
    return {path.relative_to(folder).as_posix(): path for path in sorted(folder.rglob('*.md'))}


def win64_files(windows_build, calculators, source, required, pacs, programs, overlays):
    """The Windows ZIP payload, {archive name: source path}; required, pacs,
    programs and overlays come from validate_assets, validate_card_pacs,
    validate_program_library and validate_overlays. Raises ValueError for
    anything missing."""
    files = {'nonpareil.exe': windows_build / 'nonpareil.exe'}
    files.update(user_documents(source))
    files.update(app_notices("windows", source))
    files.update(runtime_files(calculators, required, target='windows'))
    for relative in pacs:
        files['cards/' + relative.as_posix()] = calculators.parent / 'cards' / relative
    # The Program Library; nonpareil.exe looks for programs/library.xml beside itself.
    for relative in programs:
        files['programs/' + relative.as_posix()] = calculators.parent / 'programs' / relative
    # The keyboard overlays; nonpareil.exe reads overlays/overlays.xml beside itself.
    for relative in overlays:
        files['overlays/' + relative.as_posix()] = calculators.parent / 'overlays' / relative
    for path in files.values():
        if not isinstance(path, bytes) and not path.is_file():
            raise ValueError(f'Missing release file: {path}')
    return files


OVERLAY_MODELS = re.compile(r'(41|10c|11c|12c|15c|16c|75c)')   # the calculators with an overlay family


def keyboard_overlays(calculators, document):
    """The overlay library's files when the catalog has a calculator with keyboard overlays (an
    HP-41, a Voyager: its View > Overlay reads them), as verify_android_assets requires them;
    none otherwise."""
    if not any(OVERLAY_MODELS.match(m.get('id', '')) for m in document.get('models', [])):
        return []
    return validate_overlays(calculators.parent / 'overlays', document.get('overlays'))


def win64_payload(windows_build, calculators, source=ROOT):
    """Dry run of the Windows ZIP payload without an APK (see package())."""
    windows_build, calculators, source = map(Path, (windows_build, calculators, source))
    required = validate_assets(calculators, source / 'nui')
    document = json.loads((calculators / 'models.json').read_text())
    pacs = validate_card_pacs(calculators.parent / 'cards', document.get('card_pacs'), source / 'pacs')
    programs = validate_program_library(calculators.parent / 'programs', document.get('program_library'))
    overlays = keyboard_overlays(calculators, document)
    return win64_files(windows_build, calculators, source, required, pacs, programs, overlays)


def package_source(output, source, xmlsrc):
    """Write the application source distribution from a tracked source tree."""
    source_files = {f'nonpareil-plus/{STOCK_ART_NOTICE}': STOCK_ART_NOTICE_TEXT}
    executables = set()
    # Tracked files, less those tools/source_policy.py keeps out of the archive.
    for mode, name in source_members(source):
        member = 'nonpareil-plus/' + name
        source_files[member] = source / name
        if mode == '100755':
            executables.add(member)
    for path in libxml_members(xmlsrc):
        member = 'nonpareil-plus/' + (LIBXML_DIR / path.relative_to(xmlsrc)).as_posix()
        source_files[member] = path
        if path.stat().st_mode & 0o111:
            executables.add(member)
    check_libxml(source, xmlsrc)
    notices = source_notices(source, xmlsrc)
    source_files.update({'nonpareil-plus/' + name: path for name, path in notices.items()})
    write_zip(output, source_files, kind='source', root=source, executables=executables)
    verify_archive(output, notices, 'nonpareil-plus/')
    core_photos.check(output)


def package(windows_build, calculators, apk, output, source=ROOT, include_source=True,
            *, windows_x86_build=None):
    windows_build, calculators, apk, output, source = map(
        Path, (windows_build, calculators, apk, output, source))
    required = validate_assets(calculators, source / 'nui')
    document = json.loads((calculators / 'models.json').read_text())
    pacs = validate_card_pacs(calculators.parent / 'cards', document.get('card_pacs'), source / 'pacs')
    programs = validate_program_library(calculators.parent / 'programs', document.get('program_library'))
    overlays = keyboard_overlays(calculators, document)
    # Check actual APK bytes, not just a staging directory or model count.
    # Android's APK packager writes UTF-8 names even when the ZIP language
    # flag is clear. Treating them as CP437 loses non-ASCII program names.
    with zipfile.ZipFile(apk) as archive:
        entries = {}
        for entry in archive.infolist():
            name = entry.filename
            if not entry.flag_bits & 0x800:
                name = name.encode('cp437').decode('utf-8')
            if name in entries:
                raise ValueError('Duplicate APK entry: ' + name)
            entries[name] = entry
        names = set(entries)
        shipped = runtime_files(calculators, required)
        for prefix, root, relatives in (('assets/', calculators, shipped),
                                        ('assets/cards/', calculators.parent / 'cards', pacs),
                                        ('assets/programs/', calculators.parent / 'programs', programs),
                                        ('assets/overlays/', calculators.parent / 'overlays', overlays)):
            for relative in sorted(relatives):
                name = prefix + str(relative)
                want = shipped[relative] if prefix == 'assets/' else root / relative
                want = want if isinstance(want, bytes) else want.read_bytes()
                if name not in entries or archive.read(entries[name]) != want:
                    raise ValueError('APK required asset missing or stale: ' + name)
        actual = {name for name in names if name.startswith('assets/cards/') and not name.endswith('/')}
        expected = {'assets/cards/' + p.as_posix() for p in pacs}
        if actual != expected or any(n.startswith('assets/calculators/cards/') for n in names):
            raise ValueError('APK contains unexpected/misplaced card-pac files.')
        actual = {name for name in names if name.startswith('assets/programs/') and not name.endswith('/')}
        if actual != {'assets/programs/' + p.as_posix() for p in programs}:
            raise ValueError('APK contains unexpected or missing program library files.')
        actual = {name for name in names if name.startswith('assets/overlays/') and not name.endswith('/')}
        if actual != {'assets/overlays/' + p.as_posix() for p in overlays}:
            raise ValueError('APK contains unexpected or missing overlay files.')
        folders = ('assets/calculators/', 'assets/faceplates/', 'assets/modules/')
        if {n[7:] for n in names if n.startswith(folders) and not n.endswith('/')} != set(shipped) - {'models.json'}:
            raise ValueError('APK contains unexpected calculator, module or faceplate files')
    verify_archive(apk, app_notices("android", source), "assets/")
    core_photos.check(apk)
    files = win64_files(windows_build, calculators, source, required, pacs, programs, overlays)
    # Asset names carry the version from VERSION.
    names = asset_names(source)
    output.mkdir(parents=True, exist_ok=True)
    write_zip(output / names['win64'], files, kind='win64', root=source, executables={'nonpareil.exe'})
    verify_archive(output / names['win64'], app_notices("windows", source))
    core_photos.check(output / names['win64'])
    shutil.copyfile(apk, output / names['apk'])
    if include_source:
        package_source(output / names['source'], source, libxml_source(windows_build, source))
    assets = [names['win64'], names['apk']]
    if windows_x86_build is not None:
        name = names['win64'].removesuffix('-win64.zip') + '-win32.zip'
        x86_files = win64_files(Path(windows_x86_build), calculators, source, required, pacs, programs, overlays)
        write_zip(output / name, x86_files, kind='win64', root=source, executables={'nonpareil.exe'})
        verify_archive(output / name, app_notices("windows", source))
        core_photos.check(output / name)
        assets.append(name)
    if include_source:
        assets.append(names['source'])
    if (output / names['web']).is_file():
        assets.append(names['web'])
    checksums = []
    for name in sorted(assets):
        with (output / name).open('rb') as stream:
            digest = hashlib.sha256()
            while chunk := stream.read(1 << 20):
                digest.update(chunk)
        checksums.append(f'{digest.hexdigest()}  {name}\n')
    (output / 'SHA256SUMS').write_text(''.join(checksums))
    return output / names['win64']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--windows-build', type=Path, default=ROOT / 'build/win64')
    parser.add_argument('--windows-x86-build', type=Path, help='also package a 32-bit Windows build')
    parser.add_argument('--calculators', type=Path, default=ROOT / 'build/all-calculators')
    parser.add_argument('--apk', type=Path, default=ROOT / 'android/app/build/outputs/apk/release/app-release-unsigned.apk')
    parser.add_argument('--output-dir', type=Path, default=ROOT / 'dist')
    parser.add_argument('--android-sdk', type=Path, default=os.environ.get('ANDROID_HOME') or os.environ.get('ANDROID_SDK_ROOT'))
    parser.add_argument('--allow-version-reuse', action='store_true',
                        help='package even if another published tag used this version (local test builds only)')
    args = parser.parse_args()
    try:
        reused = version_problems()
        if reused and not args.allow_version_reuse:
            raise ValueError('; '.join(reused) + ' (tools/check_version.py)')
        if not args.apk.is_file():
            raise ValueError(f'Missing Android APK: {args.apk}')
        if args.android_sdk is None:
            raise ValueError('Set ANDROID_HOME or pass --android-sdk to align the APK')
        with tempfile.TemporaryDirectory() as tmp:
            normalized = Path(tmp) / 'app.apk'
            tools = args.android_sdk/'build-tools/35.0.0'
            if debuggable(args.apk, tools):
                raise ValueError(f'{args.apk} is a debug build: build :app:assembleRelease')
            normalize_apk(args.apk, normalized, tools)
            archive = package(args.windows_build, args.calculators, normalized, args.output_dir,
                              windows_x86_build=args.windows_x86_build)
    except (ValueError, OSError, zipfile.BadZipFile) as error:
        parser.exit(1, f'Cannot package native release: {error}\n')
    print(archive)


if __name__ == '__main__':
    main()
