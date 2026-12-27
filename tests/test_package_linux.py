#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/package_linux.py on a small fixture payload: the .deb's control data, layout and links, the
desktop entry, Qt's LGPL notice (exact bytes of the system's text), which libraries an AppImage
leaves to the system, and that two builds of one commit give the same files."""
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import package_linux as pl  # noqa: E402

failures = 0


def check(condition, message):
    global failures
    if not condition:
        print('FAIL', message)
        failures += 1


# The Qt notice is the system's exact LGPL-3 text and names what it refers to.
notices = pl.qt_notices()
check(notices['LICENSES/Qt-LGPL-3.0.txt'] == pl.LGPL.read_bytes(), 'LGPL text is not the exact system text')
check(b'LICENSES/GPL-3.0.txt' in notices['Qt-notice.txt'] and b'replace' in notices['Qt-notice.txt'],
      'the Qt notice must say what the LGPL refers to and that Qt can be replaced')

# The libraries an AppImage leaves to the system: the C library and the hardware and server clients,
# never Qt or the general-purpose libraries.
for name in ('libc.so.6', 'libm.so.6', 'ld-linux-x86-64.so.2', 'libGL.so.1', 'libEGL.so.1', 'libpulse.so.0',
             'libpulse-simple.so.0', 'libwayland-client.so.0', 'libX11.so.6', 'libxcb.so.1', 'libasound.so.2'):
    check(pl.SYSTEM_LIBS.match(name), f'{name} must stay the system\'s')
for name in ('libQt6Multimedia.so.6', 'libQt6Core.so.6', 'libQt6Widgets.so.6', 'libxcb-cursor.so.0', 'libicuuc.so.74', 'libxml2.so.2',
             'libfreetype.so.6', 'libxkbcommon.so.0', 'libxkbcommon-x11.so.0'):
    check(not pl.SYSTEM_LIBS.match(name), f'{name} must be bundled')

# The file types: a state (.nst), a skin (.kml) and a configuration (.lod); the desktop entry names exactly the types the MIME file defines,
# and the skin's .kml glob must weigh less than other programs' (Google Earth's) so it never takes over their files.
import xml.etree.ElementTree as ET
ns = '{http://www.freedesktop.org/standards/shared-mime-info}'
types = {t.get('type'): [(g.get('pattern'), int(g.get('weight', '50'))) for g in t.iter(ns + 'glob')]
         for t in ET.fromstring(pl.mime_packages()).iter(ns + 'mime-type')}
check(types == {'application/x-nonpareil-state': [('*.nst', 50)], 'application/x-nonpareil-skin': [('*.kml', 40)],
                'application/x-nonpareil-configuration': [('*.lod', 50)]}, f'MIME types: {types}')
mime_line = [l for l in pl.desktop_entry('x').decode().splitlines() if l.startswith('MimeType=')][0]
check(set(mime_line[9:].rstrip(';').split(';')) == set(types), f'the desktop entry names {mime_line}, the MIME file defines {sorted(types)}')

check(b'Exec=nonpareil-plus %f' in pl.desktop_entry('nonpareil-plus') and b'Icon=nonpareil-plus' in pl.desktop_entry('x'),
      'desktop entry')

# The .deb's Depends: every name must be a real package on both distributions. These are the packages
# the Depends line names that exist on each; checked on 2026-12-20 with `apt-cache policy NAME` in the
# ubuntu:24.04 image (archive.ubuntu.com, noble and noble-updates) and the debian:trixie image
# (deb.debian.org), and by installing the .deb in both (tools/test_deb_install.py).
EXISTS = {
    'ubuntu 24.04': {'libc6', 'libstdc++6', 'libgcc-s1', 'libqt6widgets6t64', 'libqt6gui6t64', 'libqt6core6t64', 'libqt6network6t64',
                     'libqt6multimedia6', 'libxml2', 'libxcb1'},
    'debian 13': {'libc6', 'libstdc++6', 'libgcc-s1', 'libqt6widgets6', 'libqt6gui6', 'libqt6core6t64', 'libqt6network6',
                  'libqt6multimedia6', 'libxml2', 'libxcb1'},
}
check('libqt6multimedia6' in pl.DEPENDS, 'Linux needs Qt Multimedia for sound')
check(b'QtMultimedia' in pl.qt_notices()['Qt-notice.txt'], 'Qt Multimedia missing from notice')
# Names that do not exist on either.
NOT_PACKAGES = {'libpulse-simple0'}


def depends_names(line):
    return [[re.sub(r' \(.*\)', '', alt).strip() for alt in group.split('|')] for group in line.split(',')]


for line in (pl.DEPENDS, pl.depends_for(['libQt6Multimedia.so.6', 'libQt6Core.so.6'])):
    groups = depends_names(line)
    for distro, names in EXISTS.items():
        for group in groups:
            check(any(n in names for n in group), f'{distro}: none of {group} is a package')
    check(not NOT_PACKAGES & {n for g in groups for n in g}, 'a name that is no package is in Depends')
    check(all(n in set().union(*EXISTS.values()) for g in groups for n in g), 'an unchecked package name in Depends')
try:
    pl.depends_for(['libQt6Core.so.6', 'libnewthing.so.1'])
    check(False, 'an unknown library must stop the build')
except ValueError as error:
    check('libnewthing.so.1' in str(error), 'the error names the library')
# The program as built links only libraries the table covers (when it is built here).
built = Path(__file__).resolve().parents[1] / 'build/native/qt/nonpareil-plus'
if built.exists():
    check(pl.depends_for(pl.needed_libraries(built)), 'the built program links a library with no package')

# An AppImage must carry what a Wayland session needs.
check(pl.wayland_missing(['libqxcb.so', 'libqwayland-egl.so'], {'libQt6WaylandClient.so.6': 1}) == '', 'a complete Wayland bundle is refused')
check('Wayland platform plugin' in pl.wayland_missing(['libqxcb.so'], {'libQt6WaylandClient.so.6': 1}), 'a bundle with no Wayland plugin is accepted')
check('libQt6WaylandClient' in pl.wayland_missing(['libqwayland-egl.so'], {}), 'a bundle with no Wayland client library is accepted')

# Only the GStreamer backend goes into the AppImage, even when the kit also has FFmpeg.
with tempfile.TemporaryDirectory() as tmp:
    plugins = Path(tmp)
    (plugins / 'multimedia').mkdir()
    for name in ('libffmpegmediaplugin.so', 'libgstreamermediaplugin.so'):
        (plugins / 'multimedia' / name).touch()
    selected = [p.name for folder, p in pl.appimage_plugins(plugins) if folder == 'multimedia']
    check(selected == ['libgstreamermediaplugin.so'], f'wrong multimedia plugins: {selected}')
    (plugins / 'multimedia' / 'libgstreamermediaplugin.so').unlink()
    try:
        pl.appimage_plugins(plugins)
        check(False, 'a missing GStreamer plugin must stop the build')
    except ValueError as error:
        check('libgstreamermediaplugin.so' in str(error), 'name the missing plugin')

# A .deb from a fixture payload.
EPOCHS = {pl.SCRIPT: 1660000000, 'VERSION': 1670000000, 'CHANGELOG.md': 1680000000}
EPOCHS.update({f'native/icons/{s}.png': 1650000000 + s for s in pl.ICON_SIZES})
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    exe = work / 'exe'
    exe.write_bytes(b'#!/bin/sh\n')
    files = {pl.PROGRAM: exe, 'README.md': b'readme', 'COPYING': b'copying', 'faceplates/15c/15c.kml': b'kml',
             'LICENSES/GPL-3.0.txt': b'gpl', **notices}
    out = work / 'out'
    out.mkdir()
    deb = pl.build_deb(files, dict.fromkeys(files, 1690000000), EPOCHS, '9.9', out, work, 1700000000)
    check(deb.name == 'nonpareil-plus-9.9-amd64.deb', f'deb name {deb.name}')
    info = subprocess.run(['dpkg-deb', '-I', str(deb)], capture_output=True, text=True).stdout
    check('Package: nonpareil-plus' in info and 'Architecture: amd64' in info and 'libqt6widgets6' in info,
          'control data')
    # The Wayland platform plugin comes with the program (apt installs recommends); qt6-wayland is a package on both
    # distributions (checked 2026-12-20 with apt-cache policy in the ubuntu:24.04 and debian:trixie images).
    check('Recommends: qt6-wayland' in info, 'the .deb does not recommend qt6-wayland')
    listing = subprocess.run(['dpkg-deb', '-c', str(deb)], capture_output=True, text=True).stdout
    check('usr/bin/nonpareil-plus -> ../lib/nonpareil-plus/nonpareil-plus' in listing, 'the /usr/bin link')
    for path in ('usr/lib/nonpareil-plus/faceplates/15c/15c.kml', 'usr/lib/nonpareil-plus/Qt-notice.txt',
                 'usr/lib/nonpareil-plus/LICENSES/Qt-LGPL-3.0.txt', 'usr/share/applications/nonpareil-plus.desktop',
                 'usr/share/doc/nonpareil-plus/copyright'):
        check(path in listing, f'{path} missing from the .deb')
    owners = {line.split()[1] for line in listing.splitlines() if line.strip()}
    check(owners == {'root/root'}, f'files must be owned by root/root, found {sorted(owners)}')
    # No user name or local path anywhere in the package's text.
    data = subprocess.run(['dpkg-deb', '--fsys-tarfile', str(deb)], capture_output=True).stdout
    check(b'/home/' not in data and b'/tmp/' not in data, 'a local path is inside the package')
    with tarfile.open(fileobj=io.BytesIO(data)) as archive:
        for size in pl.ICON_SIZES:
            name = f'./usr/share/icons/hicolor/{size}x{size}/apps/{pl.PROGRAM}.png'
            check(archive.extractfile(name).read() == (ROOT / f'native/icons/{size}.png').read_bytes(),
                  f'wrong hicolor image at {size}')
    appdir = work / 'AppDir'
    pl.install_icons(appdir, EPOCHS, appimage=True)
    check((appdir / '.DirIcon').resolve() == appdir / 'nonpareil-plus.png' and
          (appdir / '.DirIcon').read_bytes() == (ROOT / 'native/icons/512.png').read_bytes(),
          'the AppImage desktop icon must use the largest drawing')

# Every file in the packages has its own time and every folder the newest in it, the package itself the given one; two
# builds of one commit are the same bytes.
STAMPS = {pl.PROGRAM: 1600000000, 'README.md': 1610000001, 'a/b.kml': 1620000003}


def twice(build):
    """The package from two builds, each in a folder of its own and with another umask."""
    made = []
    for umask in (0o022, 0o077):
        with tempfile.TemporaryDirectory() as tmp:
            before = os.umask(umask)
            work = Path(tmp)
            (work / 'out').mkdir()
            (work / 'exe').write_bytes(b'#!/bin/sh\n')
            made.append(build(work, {pl.PROGRAM: work / 'exe', 'README.md': b'readme', 'a/b.kml': b'kml'}).read_bytes())
            os.umask(before)
    check(made[0] == made[1], 'two builds of one commit differ')
    return made[0]


def deb_times(deb):
    """The times of the members of a .deb, an ar archive, and {path: time} of what is in the two that are tar archives."""
    members, times, at = set(), {}, 8
    while at < len(deb):
        name, size = deb[at:at + 16].decode().strip(), int(deb[at + 48:at + 58])
        members.add(int(deb[at + 16:at + 28]))
        if '.tar' in name:
            with tarfile.open(fileobj=io.BytesIO(deb[at + 60:at + 60 + size])) as archive:
                times.update({name.split('.')[0] + '/' + member.name.removeprefix('.').strip('/'): int(member.mtime)
                              for member in archive})
        at += 60 + size + size % 2
    return members, times


def with_folders(files):
    """The times of the files and of the folders above them, '.' the top one."""
    result = dict(files)
    for name, when in files.items():
        for folder in map(str, Path(name).parents):
            result[folder] = max(result.get(folder, when), when)
    return result


def small_appimage(work, files, stamps, when):
    app = work / 'AppDir'
    pl.write_tree(files, app / 'usr/lib')
    os.symlink('usr/lib/' + pl.PROGRAM, app / 'AppRun')
    pl.finish(app, {'AppRun': 1630000005, **{'usr/lib/' + name: stamp for name, stamp in stamps.items()}})
    with mock.patch.object(pl, 'check_runtime', lambda runtime: b'\x7fELF'):
        return pl.build_appimage(app, '9.9', work / 'out', 'runtime', when)


squashfs = shutil.which('mksquashfs') and shutil.which('unsquashfs')
if not squashfs:
    print('SKIP the times in an AppImage: no squashfs-tools')
lib, share = f'usr/lib/{pl.PROGRAM}/', 'usr/share/'
for when in (1700000000, int(time.time()) + 7200):   # and a commit that is ahead of this computer's clock
    for stamps in (STAMPS, {**STAMPS, 'README.md': when + 50}):   # and a file newer than the commit is not cut to it
        members, times = deb_times(twice(
            lambda work, files: pl.build_deb(files, stamps, EPOCHS, '9.9', work / 'out', work, when)))
        icons = [name for name in times if name.endswith('.png')]
        made = {**dict.fromkeys((f'usr/bin/{pl.PROGRAM}', f'{share}applications/{pl.PROGRAM}.desktop',
                                 f'{share}mime/packages/{pl.PROGRAM}.xml', f'{share}doc/{pl.PROGRAM}/copyright'), 1660000000),
                f'{share}doc/{pl.PROGRAM}/changelog.gz': 1680000000,
                **{f'usr/share/icons/hicolor/{s}x{s}/apps/{pl.PROGRAM}.png': EPOCHS[f'native/icons/{s}.png']
                   for s in pl.ICON_SIZES}, **{lib + name: stamp for name, stamp in stamps.items()}}
        expected = {'data/' + name.removeprefix('.'): stamp for name, stamp in with_folders(made).items()}
        expected.update({'control/': 1670000000, 'control/control': 1670000000})
        check(icons and times == expected, f'times in the .deb: {sorted(set(times.items()) ^ set(expected.items()))}')
        check(members == {max(when, *stamps.values())}, f'the times of the .deb itself: {members}')
        if not squashfs:
            continue
        with mock.patch.dict(os.environ, SOURCE_DATE_EPOCH=str(when)):   # as tools/linux_packages.sh sets it
            image = twice(lambda work, files: small_appimage(work, files, stamps, when))[4:]
        check(int.from_bytes(image[8:12], 'little') == when, 'the time of the AppImage\'s file system')
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / 'image').write_bytes(image)
            before = os.umask(0o022)   # unsquashfs applies it
            subprocess.run(['unsquashfs', '-quiet', '-no-progress', '-d', f'{tmp}/tree', f'{tmp}/image'], check=True)
            os.umask(before)
            tree = Path(tmp) / 'tree'
            times = {path.relative_to(tree).as_posix(): int(path.lstat().st_mtime) for path in [tree, *tree.rglob('*')]}
            modes = {path.lstat().st_mode & 0o777 for path in tree.rglob('*') if not path.is_symlink()}
        expected = with_folders({'AppRun': 1630000005, **{'usr/lib/' + name: stamp for name, stamp in stamps.items()}})
        check(times == expected, f'times in the AppImage: {sorted(set(times.items()) ^ set(expected.items()))}')
        check(modes == {0o755, 0o644}, f'permissions in the AppImage: {sorted(map(oct, modes))}')

# A file nobody gave a time stops the build.
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / 'new').write_bytes(b'x')
    try:
        pl.finish(Path(tmp), {})
        check(False, 'a file without a time was accepted')
    except KeyError:
        pass
# The program's time is that of its newest source; its fonts and the headers it shares with the Windows program count, that
# program's own files do not. The distribution's text keeps its own time.
from package_times import PackageTimes  # noqa: E402
for newest, counts in (('native/qt/main.cpp', True), ('native/win32_ux.h', True), ('third_party/hpprinter/HPprinter.ttf', True),
                       ('native/app.c', True), ('native/win32.c', False), ('native/web.c', False), ('native/android.c', False)):
    epochs = {'src/a.c': 5, 'README.md': 7, 'tools/package_linux.py': 8, newest: 9}
    stamps = pl.payload_times({pl.PROGRAM: b'', 'README.md': b'', **notices}, PackageTimes(ROOT, epochs=epochs))
    check(stamps == {pl.PROGRAM: 9 if counts else 5, 'README.md': 7, 'Qt-notice.txt': 8,
                     'LICENSES/Qt-LGPL-3.0.txt': int(pl.LGPL.stat().st_mtime)}, f'{newest}: {stamps}')
with mock.patch.dict(os.environ, SOURCE_DATE_EPOCH='5'):
    check(pl.package_time() == 5, 'SOURCE_DATE_EPOCH is not used')

# Each bundled library's package copyright file is found and shipped as it is.
core = Path('/lib/x86_64-linux-gnu/libQt6Core.so.6')
if core.exists():
    shipped = pl.bundled_copyrights([core])
    check(any(name.endswith('libqt6core6t64.txt') or name.endswith('libqt6core6.txt') for name in shipped),
          'the copyright of the bundled Qt package was not found')
    check(all(data for data in shipped.values()), 'an empty copyright file')

# check_exe: a program with a run path from the build machine is refused; a plain one passes.
with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp) / 'a.c'
    src.write_text('int main(void){return 0;}\n')
    plain, ranked = Path(tmp) / 'plain', Path(tmp) / 'ranked'
    subprocess.run(['gcc', str(src), '-o', str(plain)], check=True)
    subprocess.run(['gcc', str(src), '-Wl,-rpath,/opt/private/lib', '-o', str(ranked)], check=True)
    pl.check_exe(plain)
    try:
        pl.check_exe(ranked)
        check(False, 'a program with a run path was accepted')
    except ValueError as error:
        check('run path' in str(error), 'wrong refusal: ' + str(error))
    try:
        pl.check_exe(src)
        check(False, 'a source file was accepted as the program')
    except ValueError:
        pass

# The AppImage runtime is pinned: a wrong file is refused, the notices name the tag, the hash and the license.
import hashlib  # noqa: E402
check(len(pl.RUNTIME_SHA256) == 64 and pl.RUNTIME_TAG != 'continuous' and pl.RUNTIME_TAG in pl.RUNTIME_URL,
      'the runtime pin must be a tagged release with a SHA-256')
with tempfile.TemporaryDirectory() as tmp:
    fake = Path(tmp) / 'runtime-x86_64'
    fake.write_bytes(b'\x7fELF' + b'not the runtime')
    try:
        pl.check_runtime(fake)
        check(False, 'an unpinned runtime was accepted')
    except ValueError as error:
        check('pinned' in str(error), 'wrong refusal: ' + str(error))
notice = pl.appimage_notices()
check(notice['LICENSES/AppImage-type2-runtime-MIT.txt'].startswith(b'MIT License') and
      pl.RUNTIME_SHA256.encode() in notice['AppImage-notice.txt'] and b'libfuse' in notice['AppImage-notice.txt'],
      'AppImage notices')

print('ok' if not failures else f'{failures} failure(s)')
sys.exit(1 if failures else 0)
