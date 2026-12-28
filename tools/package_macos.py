#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Package the Qt front end for macOS: Nonpareil+.app in nonpareil-plus.dmg.

    python3 tools/package_macos.py --exe build/qt-macos-universal/native/qt/nonpareil-plus \\
        --calculators build/all-calculators --macdeployqt QT/bin/macdeployqt

The DMG name is fixed. VERSION is written into the app's Info.plist. The payload is the
Windows ZIP's (tools/package_native.py): README and guides, the notices of tools/release_notices.py,
the faceplates and calculators of runtime_layout.py, the card pacs, the Program Library
and the keyboard overlays. Data lives in Contents/Resources so the bundled program finds
it at ../Resources/faceplates. The app icon is generated from native/macos/icon.png. Qt is copied
in by macdeployqt from the official universal kit. The bundle is ad-hoc signed so it runs
on this Mac; Developer ID and notarization are out of scope.

While the official kit and the toolchain still provide x86_64, the program and the
bundled Qt must be universal (arm64 and x86_64). When they no longer do, a host-arch
app is packed under the same DMG name.

Every file of ours has the time of its own last change and Qt's files that of the kit, as in the Linux
packages (tools/package_times.py). That needs the full Git history; without it the DMG is made all the same.
"""
import argparse
import hashlib
import json
import os
import plistlib
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

from release_notices import app_notices  # noqa: E402
from runtime_layout import runtime_files  # noqa: E402
from native_version import version_pair  # noqa: E402
from verify_android_assets import validate_assets  # noqa: E402
from card_pac_assets import validate as validate_card_pacs  # noqa: E402
from program_library import validate as validate_program_library  # noqa: E402
from package_native import keyboard_overlays, user_documents  # noqa: E402
from package_linux import finish, package_time  # noqa: E402
from package_times import PackageTimes  # noqa: E402

PROGRAM = 'nonpareil-plus'
APP_NAME = 'Nonpareil+'
ICON_FILE = 'Nonpareil+.icns'
DMG_NAME = 'nonpareil-plus.dmg'
BUNDLE_ID = 'com.nonpareil-plus'
MIN_MACOS = '14.4'
QT_VERSION = '6.12.1'
QT_BASE = ('https://download.qt.io/online/qtsdkrepository/mac_x64/desktop/'
           'qt6_6121/qt6_6121/qt.qt6.6121.clang_64')
# Official Qt 6.12.1 macOS desktop kit, universal clang_64. qtbase holds the frameworks,
# plugins, CMake files and macdeployqt. SHA-256 checked on 2026-12-25.
QT_ARCHIVES = {
    'qtbase': {
        'file': '6.12.1-0-202611180803qtbase-MacOS-MacOS_26-Clang-MacOS-MacOS_26-X86_64-ARM64.7z',
        'sha256': 'e62976c77ce878b1aa04eac204a5e77eafe08cba7aae7fbf545f00b7df12978c',
    },
    'qtmultimedia': {
        'base': QT_BASE.replace('6121.clang_64', '6121.addons.qtmultimedia.clang_64'),
        'file': '6.12.1-0-202611180803qtmultimedia-MacOS-MacOS_26-Clang-MacOS-MacOS_26-X86_64-ARM64.7z',
        'sha256': 'e0a541f6d39e4f74ffe0baf09d1a336d76b53d5190bb9e2e5f241129c05c689f',
    },
}
LGPL = ROOT / 'LICENSES' / 'Qt-LGPL-3.0.txt'
FORBIDDEN = (b'/opt/homebrew', b'/usr/local/opt', b'/usr/local/Cellar')


def sha256(path):
    digest = hashlib.sha256()
    with open(path, 'rb') as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b''):
            digest.update(chunk)
    return digest.hexdigest()


def macho_arches(path):
    """Architectures in a Mach-O file, from lipo."""
    out = subprocess.run(['lipo', '-info', str(path)], capture_output=True, text=True)
    if out.returncode:
        raise ValueError(f'{path} is not a Mach-O file')
    text = (out.stdout or out.stderr).strip()
    if 'Architectures in the fat file:' in text:
        return text.split(':', 1)[1].split()
    if 'architecture:' in text:
        return [text.rsplit('architecture:', 1)[1].strip()]
    raise ValueError(f'{path}: lipo did not name an architecture ({text})')


def is_macho(path):
    head = Path(path).read_bytes()[:4]
    return head in (b'\xcf\xfa\xed\xfe', b'\xfe\xed\xfa\xcf', b'\xca\xfe\xba\xbe',
                    b'\xbe\xba\xfe\xca', b'\xca\xfe\xba\xbf', b'\xbf\xba\xfe\xca')


def universal_possible(qt_root=None):
    """True while this toolchain and the official Qt kit still provide x86_64."""
    with tempfile.TemporaryDirectory(prefix='np-univ-') as tmp:
        src = Path(tmp) / 'probe.c'
        out = Path(tmp) / 'probe'
        src.write_text('int main(void){return 0;}\n')
        probe = subprocess.run(
            ['clang', '-arch', 'x86_64', '-arch', 'arm64', str(src), '-o', str(out)],
            capture_output=True)
        if probe.returncode or not out.is_file():
            return False
        if not {'arm64', 'x86_64'} <= set(macho_arches(out)):
            return False
    if qt_root:
        core = Path(qt_root) / 'lib' / 'QtCore.framework' / 'Versions' / 'A' / 'QtCore'
        if core.is_file():
            arches = set(macho_arches(core))
            return {'arm64', 'x86_64'} <= arches
    return True


def check_exe(exe, universal):
    exe = Path(exe)
    if not exe.is_file() or not is_macho(exe):
        raise ValueError(f'{exe} is not a Mach-O program')
    arches = set(macho_arches(exe))
    if universal and not {'arm64', 'x86_64'} <= arches:
        raise ValueError(f'{exe} is {sorted(arches)}; the package needs arm64 and x86_64')
    if not arches:
        raise ValueError(f'{exe} has no architecture')
    return arches


def qt_notices():
    """The Qt notices the macOS package carries (Qt is linked dynamically and unmodified)."""
    if not LGPL.is_file():
        raise ValueError('LICENSES/Qt-LGPL-3.0.txt is missing')
    notice = (
        'Nonpareil+ for macOS uses Qt 6 (QtCore, QtGui, QtWidgets, QtNetwork, QtConcurrent, QtMultimedia\n'
        'and the Qt Darwin multimedia plugin) under the GNU Lesser\n'
        'General Public License, version 3 (LICENSES/Qt-LGPL-3.0.txt; it refers to the GNU GPL version 3,\n'
        'LICENSES/GPL-3.0.txt).\n'
        'Copyright (C) The Qt Company Ltd. and other contributors.\n\n'
        'Qt is linked as shared libraries and is not modified. You may replace the Qt frameworks and plugins in\n'
        'Nonpareil+.app/Contents/Frameworks and PlugIns with another build of the same major version.\n'
        'The source of Qt is at https://download.qt.io/official_releases/qt/.\n')
    return {'LICENSES/Qt-LGPL-3.0.txt': LGPL.read_bytes(), 'Qt-notice.txt': notice.encode()}


def payload(exe, calculators, source=ROOT, universal=True):
    """{path below Contents/Resources: source path or bytes}, plus the program separately."""
    exe, calculators, source = map(Path, (exe, calculators, source))
    check_exe(exe, universal)
    required = validate_assets(calculators, source / 'nui')
    document = json.loads((calculators / 'models.json').read_text())
    pacs = validate_card_pacs(calculators.parent / 'cards', document.get('card_pacs'), source / 'pacs')
    programs = validate_program_library(calculators.parent / 'programs', document.get('program_library'))
    overlays = keyboard_overlays(calculators, document)
    files = user_documents(source)
    files.update(app_notices('macos', source))
    files.update(qt_notices())
    files.update({str(k): v for k, v in runtime_files(calculators, required, target='macos').items()})
    for prefix, folder, relatives in (('cards/', 'cards', pacs), ('programs/', 'programs', programs),
                                      ('overlays/', 'overlays', overlays)):
        for relative in relatives:
            files[prefix + relative.as_posix()] = calculators.parent / folder / relative
    for name, path in files.items():
        if not isinstance(path, bytes) and not path.is_file():
            raise ValueError(f'Missing release file: {name} ({path})')
    return files


def document_types():
    """What the Finder offers this program for, as the Linux package does (tools/package_linux.py). Never the default for
    a .kml, which is Google Earth's too."""
    return [{'CFBundleTypeName': name, 'CFBundleTypeExtensions': [extension], 'CFBundleTypeRole': 'Editor',
             'LSHandlerRank': rank}
            for name, extension, rank in (('Nonpareil+ calculator state', 'nst', 'Owner'),
                                          ('Nonpareil+ calculator skin', 'kml', 'Alternate'),
                                          ('Nonpareil+ calculator configuration', 'lod', 'Alternate'))]


def info_plist(source=ROOT):
    name, code = version_pair(source)
    return {
        'CFBundleDevelopmentRegion': 'en',
        'CFBundleDisplayName': APP_NAME,
        'CFBundleDocumentTypes': document_types(),
        'CFBundleExecutable': PROGRAM,
        'CFBundleIconFile': 'Nonpareil+',
        'CFBundleIdentifier': BUNDLE_ID,
        'CFBundleInfoDictionaryVersion': '6.0',
        'CFBundleName': APP_NAME,
        'CFBundlePackageType': 'APPL',
        'CFBundleShortVersionString': name,
        'CFBundleVersion': str(code),
        'LSMinimumSystemVersion': MIN_MACOS,
        'NSHighResolutionCapable': True,
        'NSPrincipalClass': 'NSApplication',
    }


def write_tree(files, destination):
    destination = Path(destination)
    for name, source in sorted(files.items()):
        target = destination / name
        target.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(source, bytes):
            target.write_bytes(source)
        else:
            shutil.copyfile(source, target)


def named_libraries(path):
    out = subprocess.run(['otool', '-L', str(path)], capture_output=True, text=True)
    return out.stdout + out.stderr


def refuse_build_paths(app):
    """Fail if a Mach-O in the bundle still names Homebrew or this checkout."""
    root = str(ROOT).encode()
    for path in Path(app).rglob('*'):
        if not path.is_file() or path.is_symlink():
            continue
        try:
            if not is_macho(path):
                continue
        except OSError:
            continue
        listing = named_libraries(path).encode()
        for needle in FORBIDDEN + (root,):
            if needle in listing:
                raise ValueError(f'{path} still names {needle.decode()}')


def assemble_app(exe, files, app, universal=True):
    app = Path(app)
    if app.exists():
        shutil.rmtree(app)
    macos = app / 'Contents' / 'MacOS'
    resources = app / 'Contents' / 'Resources'
    macos.mkdir(parents=True)
    resources.mkdir(parents=True)
    program = macos / PROGRAM
    shutil.copyfile(exe, program)
    program.chmod(0o755)
    (app / 'Contents' / 'Info.plist').write_bytes(plistlib.dumps(info_plist(), sort_keys=True))
    (app / 'Contents' / 'PkgInfo').write_bytes(b'APPL????')
    write_tree(files, resources)
    master = ROOT / 'native' / 'macos' / 'icon.png'
    if not master.is_file():
        raise ValueError(f'Missing macOS icon master: {master}')
    with tempfile.TemporaryDirectory(prefix='np-macos-icon-') as icon_tmp:
        subprocess.run([sys.executable, str(ROOT / 'tools' / 'macos_iconset.py'),
                        '--out', icon_tmp], check=True)
        icon = Path(icon_tmp) / ICON_FILE
        if not icon.is_file():
            raise ValueError(f'Missing macOS icon: {icon}')
        shutil.copyfile(icon, resources / ICON_FILE)
    check_exe(program, universal)
    return app


def stamp_app(app, files, times, qt_root, when):
    """Give every file in the app its time and every folder the newest in it (package_linux.finish). files: the payload in
    Contents/Resources; qt_root: the kit Qt was copied from; when: the time of what is made here (links, the signature)."""
    contents = Path(app) / 'Contents'
    epochs = times.epochs
    script = epochs['tools/package_macos.py']
    ours = {f'Resources/{name}': stamp for name, stamp in times.files(list(files), 'macos').items()}
    ours.update({
        f'Resources/{ICON_FILE}': max(epochs['native/macos/icon.png'], epochs['tools/macos_iconset.py']),
        'Info.plist': max(epochs['VERSION'], script),
        'PkgInfo': script,
        f'MacOS/{PROGRAM}': epochs[times.program('macos')]})
    stamps = {}
    for path in contents.rglob('*'):
        name = path.relative_to(contents)
        if name.as_posix() in ours:
            stamps[f'Contents/{name.as_posix()}'] = ours[name.as_posix()]
            continue
        kit = Path(qt_root) / {'Frameworks': 'lib', 'PlugIns': 'plugins'}.get(name.parts[0], '') / Path(*name.parts[1:])
        copied = name.parts[0] in ('Frameworks', 'PlugIns') and not path.is_symlink() and kit.is_file()
        stamps[f'Contents/{name.as_posix()}'] = int(kit.stat().st_mtime) if copied else when
    finish(Path(app), stamps)


DARWIN_PLUGIN = 'libdarwinmediaplugin.dylib'
FFMPEG = ('libffmpeg', 'libavcodec.', 'libavformat.', 'libavutil.', 'libavfilter.', 'libavdevice.',
          'libswscale.', 'libswresample.', 'libpostproc.')


def unwanted_codecs(contents):
    for folder in (contents / 'Frameworks', contents / 'PlugIns'):
        for path in folder.rglob('*.dylib'):
            if path.name.startswith(FFMPEG):
                yield path


def deploy_qt(app, macdeployqt):
    macdeployqt = Path(macdeployqt)
    if not macdeployqt.is_file():
        raise ValueError(f'macdeployqt is missing: {macdeployqt}')
    subprocess.run([str(macdeployqt), str(app), '-always-overwrite'], check=True)
    # macdeployqt may install both backends. Keep only Darwin in our temporary
    # bundle. Leave the original Qt installation (including NP_QT_ROOT) alone.
    contents = Path(app) / 'Contents'
    for path in unwanted_codecs(contents):
        path.unlink()
    plugin = contents / 'PlugIns' / 'multimedia' / DARWIN_PLUGIN
    if not plugin.is_file():
        plugin.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(macdeployqt.parent.parent / 'plugins' / 'multimedia' / DARWIN_PLUGIN, plugin)


def sign_app(app):
    subprocess.run(['codesign', '--force', '--deep', '--sign', '-', str(app)], check=True)
    subprocess.run(['codesign', '--verify', '--deep', str(app)], check=True)


def check_bundle_qt(app, universal):
    contents = Path(app) / 'Contents'
    binaries = [contents / 'PlugIns' / 'multimedia' / DARWIN_PLUGIN]
    for name in ('QtCore', 'QtConcurrent', 'QtMultimedia'):
        framework = contents / 'Frameworks' / f'{name}.framework'
        binary = framework / 'Versions' / 'A' / name
        binaries.append(binary if binary.is_file() else framework / name)
    for binary in binaries:
        if not binary.is_file():
            raise ValueError(f'{app} has no bundled {binary.name}')
        if universal and not {'arm64', 'x86_64'} <= set(macho_arches(binary)):
            raise ValueError(f'bundled {binary.name} needs arm64 and x86_64')
    for path in unwanted_codecs(contents):
        raise ValueError(f'unexpected codec in bundle: {path}')


def verify_dmg(output, name):
    """Mount the finished disk image where nothing else is and check the signature of the app in it."""
    with tempfile.TemporaryDirectory(prefix='np-dmg-mount-') as mount:
        subprocess.run(['diskutil', 'image', 'attach', '--readOnly', '--nobrowse', '--mountPoint', mount, str(output)],
                       check=True, capture_output=True)
        try:
            subprocess.run(['codesign', '--verify', '--deep', '--strict', str(Path(mount) / name)], check=True)
        finally:
            if subprocess.run(['diskutil', 'eject', mount], capture_output=True).returncode:   # still in use
                subprocess.run(['diskutil', 'eject', 'force', mount], check=True, capture_output=True)
    print(f'package_macos: verified the signature of {name} in {Path(output).name}')


def write_dmg(app, output):
    """Make the disk image. One whose app does not pass codesign is deleted."""
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.exists():
        output.unlink()
    with tempfile.TemporaryDirectory(prefix='np-dmg-') as tmp:
        stage = Path(tmp) / 'stage'
        stage.mkdir()
        copy = stage / Path(app).name
        shutil.copytree(app, copy, symlinks=True)
        # stamp_app ran after signing: what goes into the image must still pass.
        subprocess.run(['codesign', '--verify', '--deep', '--strict', str(copy)], check=True)
        os.symlink('/Applications', stage / 'Applications')
        # Not hdiutil, which is deprecated and gives every link the time of this build.
        subprocess.run(
            ['diskutil', 'image', 'create', 'from', '--format', 'UDZO', '--volumeName', APP_NAME, str(stage), str(output)],
            check=True, capture_output=True)
    try:
        verify_dmg(output, Path(app).name)
    except BaseException:
        output.unlink(missing_ok=True)
        raise
    return output


def package(exe, calculators, output_dir, macdeployqt, source=ROOT, universal=None, deploy=True):
    if universal is None:
        universal = universal_possible(Path(macdeployqt).resolve().parent.parent if macdeployqt else None)
    files = payload(exe, calculators, source, universal=universal)
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    try:
        if not (Path(source) / '.git').exists():
            raise ValueError('not a Git checkout')   # nor the repository around it, which has other files
        times = PackageTimes(source)
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        times = None   # a source ZIP or a shallow clone
        print(f'package_macos: the files keep the time of this build ({error})', file=sys.stderr)
    with tempfile.TemporaryDirectory(prefix='np-macos-') as tmp:
        app = Path(tmp) / f'{APP_NAME}.app'
        assemble_app(exe, files, app, universal=universal)
        if deploy:
            deploy_qt(app, macdeployqt)
            check_bundle_qt(app, universal)
            refuse_build_paths(app)
        sign_app(app)
        if times:   # after signing, which writes the programs again; a signature does not cover the times
            stamp_app(app, files, times, Path(macdeployqt).resolve().parent.parent, package_time(source))
        dmg = write_dmg(app, output_dir / DMG_NAME)
    return dmg


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--exe', type=Path, required=True, help='the built nonpareil-plus')
    parser.add_argument('--calculators', type=Path, default=ROOT / 'build/all-calculators')
    parser.add_argument('--output-dir', type=Path, default=ROOT / 'dist')
    parser.add_argument('--macdeployqt', type=Path, required=True)
    parser.add_argument('--host-arch', action='store_true',
                        help='pack a host-arch app (used when universal is no longer possible)')
    args = parser.parse_args()
    universal = False if args.host_arch else universal_possible(args.macdeployqt.resolve().parent.parent)
    print(package(args.exe, args.calculators, args.output_dir, args.macdeployqt, universal=universal))


if __name__ == '__main__':
    main()
