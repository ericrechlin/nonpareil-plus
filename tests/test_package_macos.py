#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/package_macos.py and tools/macos_deploy.py: the app bundle layout, Info.plist version,
Resources payload paths, ad-hoc signature, both architectures while universal is possible,
the fixed DMG name, and the deploy gate refusing to publish when a stubbed check fails."""
import json
import os
import plistlib
import re
import stat
import subprocess
import sys
import tempfile
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import macos_deploy as deploy  # noqa: E402
import package_macos as pm  # noqa: E402
from native_version import version_pair  # noqa: E402
from package_native import user_documents  # noqa: E402
from package_times import PackageTimes  # noqa: E402

failures = 0


def check(condition, message):
    global failures
    if not condition:
        print('FAIL', message)
        failures += 1


def compile_stub(path, universal):
    path = Path(path)
    src = path.with_suffix('.c')
    src.write_text('int main(void){return 0;}\n')
    command = ['clang', '-o', str(path), str(src)]
    if universal:
        command[1:1] = ['-arch', 'arm64', '-arch', 'x86_64', '-mmacosx-version-min=14.4']
    subprocess.run(command, check=True, capture_output=True)
    path.chmod(path.stat().st_mode | stat.S_IEXEC)
    return path


check(pm.DMG_NAME == 'nonpareil-plus.dmg', 'DMG name is nonpareil-plus.dmg')
plist = pm.info_plist()
name, code = version_pair()
check(plist['CFBundleShortVersionString'] == name, 'Info.plist short version comes from VERSION')
check(plist['CFBundleVersion'] == str(code), 'Info.plist bundle version comes from VERSION code')
check(plist['LSMinimumSystemVersion'] == '14.4', 'minimum macOS is 14.4')
check(plist['CFBundleExecutable'] == 'nonpareil-plus', 'bundle executable name')
check({t['CFBundleTypeExtensions'][0]: t['LSHandlerRank'] for t in plist['CFBundleDocumentTypes']} ==
      {'nst': 'Owner', 'kml': 'Alternate', 'lod': 'Alternate'}, 'the Finder offers the app for its files')
check(plist['CFBundleIconFile'] == 'Nonpareil+', 'bundle icon is Nonpareil+')
check((ROOT / 'native' / 'macos' / 'icon.png').is_file(), 'macOS icon master is present')
check(not (ROOT / 'native' / 'macos' / 'Nonpareil+.iconset').exists(),
      'generated iconset is a build product, not a source')
check(not (ROOT / 'native' / 'macos' / 'Nonpareil+.icns').exists(),
      'generated icns is a build product, not a source')

notices = pm.qt_notices()
check(notices['LICENSES/Qt-LGPL-3.0.txt'] == pm.LGPL.read_bytes(), 'LGPL text is the vendored file')
check(b'replace' in notices['Qt-notice.txt'], 'the Qt notice says Qt can be replaced')

check(b'QtMultimedia' in notices['Qt-notice.txt'] and b'Darwin' in notices['Qt-notice.txt'],
      'the notice covers Qt Multimedia and its Darwin plugin')
check('qtmultimedia' in pm.QT_ARCHIVES, 'the macOS kit includes Qt Multimedia')

# The same Qt program as on Linux: faces from the folders and variants.txt, models.json only for the card collections.
with tempfile.TemporaryDirectory() as tmp:
    calculators = Path(tmp) / 'calculators'
    face = calculators / 'x-adaptive'
    face.mkdir(parents=True)
    names = ('x.face', 'x.kml', 'x.ncd')
    for item in names:
        (face / item).write_bytes(b'fixture')
    (calculators / 'x').mkdir()
    (calculators / 'x' / 'x.kml').write_bytes(b'fixture')
    (calculators / 'models.json').write_text(json.dumps({
        'card_pacs': {'collections': [{'id': 'second', 'cards': [1]}, {'id': 'first', 'cards': []}]},
        'models': [{'id': 'x', 'adaptive': {'variant': 'adaptive', 'files': list(names)}}]}))
    required = {Path('models.json'), *(Path('x-adaptive', item) for item in names)}
    with patch.object(pm, 'check_exe'), patch.object(pm, 'validate_assets', return_value=required), \
            patch.object(pm, 'validate_card_pacs', return_value=[]), \
            patch.object(pm, 'validate_program_library', return_value=[]):
        files = pm.payload(calculators / 'unused', calculators)
    check(json.loads(files['models.json']) == {'card_pacs': {'collections': [{'id': 'second'}, {'id': 'first'}]}},
          'models.json holds only the card collections, in their order')
    check('faceplates/variants.txt' in files and 'faceplates/x-adaptive/x.kml' in files,
          'the faces come with their folders and variants.txt')

# The README and guides of the Windows and Linux packages, and every link in them leads to a file of the package.
guides = user_documents(ROOT)
check({name: files.get(name) for name in guides} == guides, 'the package has the user README and its guides')
for path, source in files.items():
    if path in guides and source == guides[path]:
        for link in re.findall(r'\]\(([^)#]+)[^)]*\)', source.read_text(encoding='utf-8')):
            if '://' not in link:
                target = os.path.normpath(os.path.join(os.path.dirname(path), link))
                check(target in files, f'{path}: {link} is not in the package')
check(b'nonpareil-plus.dmg' in guides['README.md'].read_bytes(), 'the user README says how to install the DMG')

# Each file in the app has the time of its own last change, a Qt file that of the kit, and the disk image's copy keeps them.
sources = subprocess.run(['git', 'ls-files'], cwd=ROOT, capture_output=True, text=True).stdout.splitlines()
if sources:
    epochs = {path: 1600000000 + number for number, path in enumerate(sources)}

    def fake_iconset(command, **kwargs):
        (Path(command[command.index('--out') + 1]) / pm.ICON_FILE).write_bytes(b'icns')
        return Result(0)

    class Result:
        def __init__(self, code):
            self.returncode = code

    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / 'program').write_bytes(b'program')
        kit = work / 'kit'
        library = Path('QtCore.framework/Versions/A/QtCore')
        (kit / 'lib' / library).parent.mkdir(parents=True)
        (kit / 'lib' / library).write_bytes(b'qt')
        os.utime(kit / 'lib' / library, (1500000000, 1500000000))
        staged = {name: source for name, source in files.items() if name in guides or name in ('models.json', 'Qt-notice.txt')}
        with patch.object(pm, 'check_exe'), patch.object(pm.subprocess, 'run', fake_iconset):
            app = pm.assemble_app(work / 'program', staged, work / 'Nonpareil+.app')
        copied = app / 'Contents' / 'Frameworks' / library
        copied.parent.mkdir(parents=True)
        copied.write_bytes(b'qt, signed')
        (app / 'Contents' / 'Frameworks' / 'QtCore.framework' / 'QtCore').symlink_to('Versions/A/QtCore')
        (app / 'Contents' / '_CodeSignature').mkdir()
        (app / 'Contents' / '_CodeSignature' / 'CodeResources').write_bytes(b'seal')
        times = PackageTimes(ROOT, epochs=epochs)
        pm.stamp_app(app, staged, times, kit, 1700000000)
        copy = work / 'stage' / app.name
        pm.shutil.copytree(app, copy, symlinks=True)
        for tree in (app, copy):
            seen = {path.relative_to(tree / 'Contents').as_posix(): int(path.lstat().st_mtime)
                    for path in tree.rglob('*') if path.is_symlink() or path.is_file()}
            expected = {f'Resources/{name}': epochs['doc/package/' + name] for name in guides}
            expected.update({
                'Resources/Qt-notice.txt': epochs['tools/package_macos.py'],
                'Resources/models.json': epochs[times.origin('models.json', 'linux')],
                'Resources/Nonpareil+.icns': max(epochs['native/macos/icon.png'], epochs['tools/macos_iconset.py']),
                'Info.plist': max(epochs['VERSION'], epochs['tools/package_macos.py']),
                'PkgInfo': epochs['tools/package_macos.py'],
                'MacOS/nonpareil-plus': epochs[times.program('macos')],
                'Frameworks/' + library.as_posix(): 1500000000,
                'Frameworks/QtCore.framework/QtCore': 1700000000,
                '_CodeSignature/CodeResources': 1700000000})
            check(seen == expected, f'times in {tree}: {sorted(set(seen.items()) ^ set(expected.items()))}')
            check(int((tree / 'Contents/Resources/doc').stat().st_mtime) ==
                  max(epochs['doc/package/' + name] for name in guides if name.startswith('doc/')),
                  'a folder has the newest time in it')

        # The copy for the disk image is verified with its times set, and nothing is made of a copy that fails. The app in
        # the finished image is verified too: one that fails there leaves no image, and none stays mounted.
        for refused in (None, 'copy', 'image'):
            commands, mounts, verified = [], [], []
            image, content = work / 'dist' / pm.DMG_NAME, work / f'image-{refused}'

            def fake_run(command, **kwargs):
                commands.append(command[:4] if command[0] == 'codesign' else command[:3])
                if '--out' in command:
                    return fake_iconset(command)
                if command[:3] == ['diskutil', 'image', 'create']:
                    pm.shutil.copytree(command[-2], content, symlinks=True)
                    Path(command[-1]).write_bytes(b'image')
                if command[:3] == ['diskutil', 'image', 'attach']:
                    check(command[-1] == str(image) and '--readOnly' in command, f'the finished image is mounted: {command}')
                    mounts.append(command[command.index('--mountPoint') + 1])
                    pm.shutil.copytree(content, mounts[-1], symlinks=True, dirs_exist_ok=True)
                if command[:2] == ['diskutil', 'eject']:
                    mounts.remove(command[-1])
                if '--strict' in command:
                    verified.append('image' if str(Path(command[-1]).parent) in mounts else 'copy')
                    readme = Path(command[-1]) / 'Contents/Resources/README.md'
                    check(int(readme.stat().st_mtime) == epochs['doc/package/README.md'], 'verified before the times were set')
                    if refused == verified[-1]:
                        raise subprocess.CalledProcessError(1, command)
                return Result(0)

            with patch.object(pm, 'check_exe'), patch.object(pm.subprocess, 'run', fake_run), \
                    patch.object(pm, 'payload', return_value=staged), patch.object(pm, 'deploy_qt'), \
                    patch.object(pm, 'check_bundle_qt'), patch.object(pm, 'refuse_build_paths'), \
                    patch.object(pm, 'PackageTimes', return_value=times), patch.object(pm, 'package_time', return_value=1700000000):
                try:
                    pm.package(work / 'program', None, work / 'dist', kit / 'bin/macdeployqt', universal=False)
                    check(not refused, 'a disk image was made of an app whose signature is refused')
                except subprocess.CalledProcessError:
                    check(refused, 'the verified app was refused')
            check(verified == (['copy'] if refused == 'copy' else ['copy', 'image']), f'{refused} refused: verified {verified}')
            check((['diskutil', 'image', 'create'] in commands) is (refused != 'copy'), f'the disk image and the signature: {commands}')
            check(not mounts, f'{refused} refused: still mounted at {mounts}')
            check(image.exists() is (refused is None), f'{refused} refused: the disk image in dist')

# Check the bundle inventory even on a machine without the Apple tools.
with tempfile.TemporaryDirectory() as tmp:
    app = Path(tmp)
    frameworks = app / 'Contents' / 'Frameworks'
    for module in ('QtCore', 'QtMultimedia', 'QtConcurrent'):
        folder = frameworks / f'{module}.framework'
        folder.mkdir(parents=True)
        (folder / module).touch()
    plugins = app / 'Contents' / 'PlugIns' / 'multimedia'
    plugins.mkdir(parents=True)
    darwin = plugins / 'libdarwinmediaplugin.dylib'
    darwin.touch()
    pm.check_bundle_qt(app, False)
    for item in (darwin, frameworks / 'QtMultimedia.framework' / 'QtMultimedia',
                 frameworks / 'QtConcurrent.framework' / 'QtConcurrent'):
        item.unlink()
        try:
            pm.check_bundle_qt(app, False)
            check(False, f'accepted a bundle without {item.name}')
        except ValueError as error:
            check(item.name in str(error), f'name the missing {item.name}')
        item.touch()
    for item in (plugins / 'libffmpegmediaplugin.dylib', frameworks / 'libavcodec.63.dylib'):
        item.touch()
        try:
            pm.check_bundle_qt(app, False)
            check(False, f'accepted a bundle with {item.name}')
        except ValueError:
            pass
        item.unlink()

# A stubbed check that fails must not publish.
class Result:
    def __init__(self, code, stdout='', stderr=''):
        self.returncode = code
        self.stdout = stdout
        self.stderr = stderr

published = []

def refuse_runner(command, **kwargs):
    published.append(command)
    if command[:2] == ['make', 'check']:
        return Result(1, 'FAILED: face-pixels\n')
    return Result(0)

check(deploy.gate_check(refuse_runner) == 1, 'a failed check stops the gate')
check(deploy.deploy(refuse_runner, packager=lambda: published.append(['packager'])) == 1,
      'a failed check stops deploy')
check(not any(cmd[:3] == ['gh', 'release', 'upload'] for cmd in published),
      'gh release upload is not reached after a failed check')
check(['packager'] not in published, 'the packager is not reached after a failed check')

with tempfile.TemporaryDirectory() as tmp:
    image = Path(tmp) / pm.DMG_NAME
    image.touch()
    check(deploy.publish(image, runner=refuse_runner) == 0 and
          published[-1][:4] == ['gh', 'release', 'upload', 'v' + name], 'DMG uses the release tag')

if sys.platform == 'darwin':
    universal = pm.universal_possible()
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        exe = compile_stub(work / 'nonpareil-plus', universal)
        arches = pm.check_exe(exe, universal)
        if universal:
            check({'arm64', 'x86_64'} <= set(arches), f'stub is universal: {arches}')
        files = {
            'README.md': b'readme',
            'faceplates/15c-adaptive/15c.kml': b'kml',
            'calculators/15c/15c.ncd': b'ncd',
        }
        app = pm.assemble_app(exe, files, work / 'Nonpareil+.app', universal=universal)
        check((app / 'Contents' / 'MacOS' / 'nonpareil-plus').is_file(), 'program is in Contents/MacOS')
        check((app / 'Contents' / 'Resources' / 'faceplates' / '15c-adaptive' / '15c.kml').is_file(),
              'faceplates are in Contents/Resources')
        bundled = app / 'Contents' / 'Resources' / 'Nonpareil+.icns'
        check(bundled.is_file() and bundled.read_bytes()[:4] == b'icns',
              'bundle carries Nonpareil+.icns')
        written = plistlib.loads((app / 'Contents' / 'Info.plist').read_bytes())
        check(written['CFBundleShortVersionString'] == name, 'written plist carries VERSION')
        link = Path('Contents/Resources/link')
        (app / link).symlink_to('README.md')
        pm.sign_app(app)
        os.utime(app / link, (1500000000, 1500000000), follow_symlinks=False)
        signed = subprocess.run(['codesign', '-dv', str(app)], capture_output=True, text=True)
        text = (signed.stdout or '') + (signed.stderr or '')
        check('Signature=adhoc' in text.replace(' ', '') or 'adhoc' in text.lower(),
              f'bundle is ad-hoc signed: {text}')
        dmg = pm.write_dmg(app, work / pm.DMG_NAME)
        check(dmg.name == 'nonpareil-plus.dmg' and dmg.is_file(), 'DMG is written as nonpareil-plus.dmg')
        attach = subprocess.run(
            ['diskutil', 'image', 'attach', '--nobrowse', '--readOnly', str(dmg)],
            capture_output=True, text=True, check=True)
        mount = None
        for line in attach.stdout.splitlines():
            if '/Volumes/' in line:
                mount = line[line.index('/Volumes/'):].strip()
        try:
            check(mount and (Path(mount) / 'Nonpareil+.app').is_dir(), 'DMG holds Nonpareil+.app')
            check(mount and (Path(mount) / 'Applications').is_symlink(), 'DMG holds the Applications link')
            check(mount and (Path(mount) / 'Nonpareil+.app' / 'Contents' / 'Resources' / 'Nonpareil+.icns').is_file(),
                  'DMG app carries Nonpareil+.icns')
            check(mount and int((Path(mount) / 'Nonpareil+.app' / link).lstat().st_mtime) == 1500000000,
                  'a link in the DMG keeps its time')
        finally:
            if mount:
                subprocess.run(['diskutil', 'eject', mount], capture_output=True)
else:
    print('SKIP package-macos bundle checks: not macOS')

print(f'{"FAIL" if failures else "PASS"} package-macos: {failures} failure(s)')
sys.exit(1 if failures else 0)
