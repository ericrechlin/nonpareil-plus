#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Package the Qt front end for Linux: a .deb and an AppImage's AppDir (and the AppImage itself).

    python3 tools/package_linux.py --exe build/nonpareil-plus --calculators build/all-calculators
    python3 tools/package_linux.py ... --appimage-runtime runtime-x86_64

Outputs, in --output-dir (dist by default), named from VERSION like the other release assets:
    nonpareil-plus-<version>-amd64.deb       sudo apt install ./nonpareil-plus-<version>-amd64.deb
    nonpareil-plus-<version>-linux-x86_64.AppDir.tar    the AppImage's directory (always)
    nonpareil-plus-<version>-x86_64.AppImage            only with --appimage-runtime: one file, no install

The payload is the Windows ZIP's (tools/package_native.py): the program, README, the notices of
tools/release_notices.py, the faceplates and calculators of runtime_layout.py, the card pacs, the
Program Library and the keyboard overlays, checked by the same validators. Added for Linux: Qt's
LGPL-3.0 notice (LICENSES/Qt-LGPL-3.0.txt, the system's exact text, with LICENSES/GPL-3.0.txt it
refers to) and Qt-notice.txt (what is linked, where its source is, that it is replaceable).

The .deb links the distribution's own Qt (Depends: libqt6widgets6 and the other libraries) and puts
the program in /usr/lib/nonpareil-plus beside its data, as the Windows front end finds them beside
the executable, with /usr/bin/nonpareil-plus a link. The AppImage carries its own Qt and the other
libraries not found on every system (the C library, the graphics drivers and the sound and display
servers' client libraries stay the system's), with each bundled package's copyright file as shipped.

The AppImage runtime is a third-party binary that is part of every AppImage: the official type2-runtime
(github.com/AppImage/type2-runtime, MIT), release RUNTIME_TAG, x86_64. The script never downloads it and
never runs it: it takes the file named by --appimage-runtime, refuses any file whose SHA-256 is not
RUNTIME_SHA256, and appends the squashfs image to it, which is all appimagetool does for a plain AppImage
(RELEASING.md says how to fetch it).

Every file in both packages has the time of its own last change: ours as in the Windows ZIP (tools/package_times.py),
one made here that of its newest source, the distribution's (Qt, the libraries, their copyright files) the time it has
in its own package. A folder has the newest time in it. The packages themselves have the time of the commit (or
SOURCE_DATE_EPOCH). The permissions do not depend on the umask, so two builds of one commit give the same packages,
byte for byte.
"""
import argparse
import gzip
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

from release_notices import app_notices  # noqa: E402
from runtime_layout import runtime_files  # noqa: E402
from native_version import release_version  # noqa: E402
from verify_android_assets import validate_assets  # noqa: E402
from card_pac_assets import validate as validate_card_pacs  # noqa: E402
from program_library import validate as validate_program_library  # noqa: E402
from package_native import keyboard_overlays, user_documents  # noqa: E402
from package_times import PackageTimes  # noqa: E402

PROGRAM = 'nonpareil-plus'
SCRIPT = 'tools/package_linux.py'   # the source of what is written here
# The AppImage runtime every AppImage embeds, pinned: a tagged release (never 'continuous') of the official
# type2-runtime, file runtime-x86_64 (944,632 bytes).
RUNTIME_TAG = '20251108'
RUNTIME_URL = f'https://github.com/AppImage/type2-runtime/releases/download/{RUNTIME_TAG}/runtime-x86_64'
RUNTIME_SHA256 = '2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d'
LGPL = Path('/usr/share/common-licenses/LGPL-3')
# What the .deb needs from the system: each shared library the program links, mapped to the package that ships it,
# written as the alternatives that name it on Ubuntu 24.04 ("noble", where Qt 6.4 is libqt6*6t64) and Debian 13
# ("trixie", where Qt 6.8 is libqt6widgets6 and libqt6gui6 but libqt6core6t64). Checked on 2026-12-20 with
# `apt-cache policy` in the ubuntu:24.04 and debian:trixie images, and by installing the .deb in both
# (tests/test_package_linux.py lists the names). The program's own link list must be covered by this table
# (depends_for), so a library added to the program cannot ship without a package behind it.
SO_PACKAGES = {
    'libc.so.6': 'libc6 (>= 2.35)', 'libm.so.6': 'libc6 (>= 2.35)', 'ld-linux-x86-64.so.2': 'libc6 (>= 2.35)',
    'libstdc++.so.6': 'libstdc++6', 'libgcc_s.so.1': 'libgcc-s1',
    'libQt6Widgets.so.6': 'libqt6widgets6t64 (>= 6.4) | libqt6widgets6 (>= 6.4)',
    'libQt6Gui.so.6': 'libqt6gui6t64 (>= 6.4) | libqt6gui6 (>= 6.4)',
    'libQt6Core.so.6': 'libqt6core6t64 (>= 6.4)',
    'libQt6Network.so.6': 'libqt6network6t64 (>= 6.4) | libqt6network6 (>= 6.4)',   # Single Instance's local sockets
    'libQt6Multimedia.so.6': 'libqt6multimedia6 (>= 6.4)',
    'libxml2.so.2': 'libxml2', 'libxcb.so.1': 'libxcb1',   # libxcb: the window's real size under X11
}


def needed_libraries(exe):
    dynamic = subprocess.run(['readelf', '-d', str(exe)], capture_output=True, text=True).stdout
    return re.findall(r'\(NEEDED\)\s+Shared library: \[([^\]]+)\]', dynamic)


def depends_for(libraries):
    """The Depends line for a program that links these libraries; a library with no package here is an error."""
    unknown = sorted(set(libraries) - set(SO_PACKAGES))
    if unknown:
        raise ValueError(f'no package is known for {", ".join(unknown)}: add it to SO_PACKAGES (and check the name '
                         'on Ubuntu 24.04 and Debian 13)')
    seen, result = set(), []
    for name in SO_PACKAGES:
        if name in libraries and SO_PACKAGES[name] not in seen:
            seen.add(SO_PACKAGES[name])
            result.append(SO_PACKAGES[name])
    return ', '.join(result)


DEPENDS = depends_for(SO_PACKAGES)   # the program as built: every library above
# Libraries an AppImage leaves to the system: the C library, and everything tied to the machine's
# graphics and sound hardware or servers (their client libraries must match the running servers).
SYSTEM_LIBS = re.compile(
    r'^(ld-linux|linux-vdso|libc\.|libm\.|libdl\.|libpthread|librt\.|libresolv|libutil|libnss|libnsl|libanl|'
    r'libGL|libEGL|libGLX|libOpenGL|libGLES|libdrm|libgbm|libvulkan|libasound|libwayland-|libX11\.|libX11-xcb|'
    r'libxcb\.|libpulse|libpipewire|libsystemd|libudev|libdbus-1|libgcc_s)')
QT_PLUGINS = ('platforms', 'wayland-decoration-client', 'wayland-graphics-integration-client',
              'wayland-shell-integration', 'xcbglintegrations', 'platforminputcontexts')


def check_exe(exe):
    """The program must be a Linux x86-64 ELF with no run path (RPATH or RUNPATH) naming the build machine."""
    head = Path(exe).read_bytes()[:20]
    if head[:4] != b'\x7fELF' or head[18:20] != b'\x3e\x00':
        raise ValueError(f'{exe} is not an x86-64 ELF program')
    dynamic = subprocess.run(['readelf', '-d', str(exe)], capture_output=True, text=True).stdout
    paths = re.findall(r'\((?:RPATH|RUNPATH)\)\s+(?:Library (?:rpath|runpath)): \[([^\]]*)\]', dynamic)
    if paths:
        raise ValueError(f'{exe} carries a run path ({paths[0]}); build without a private library folder')


def payload(exe, calculators, source=ROOT):
    """{path below the program's folder: source path or bytes}, validated like the Windows ZIP."""
    exe, calculators, source = map(Path, (exe, calculators, source))
    check_exe(exe)
    required = validate_assets(calculators, source / 'nui')
    document = json.loads((calculators / 'models.json').read_text())
    pacs = validate_card_pacs(calculators.parent / 'cards', document.get('card_pacs'), source / 'pacs')
    programs = validate_program_library(calculators.parent / 'programs', document.get('program_library'))
    overlays = keyboard_overlays(calculators, document)
    files = {PROGRAM: exe, **user_documents(source)}
    files.update(app_notices('linux', source))
    files.update(qt_notices())
    files.update({str(k): v for k, v in runtime_files(calculators, required).items()})
    for prefix, folder, relatives in (('cards/', 'cards', pacs), ('programs/', 'programs', programs),
                                      ('overlays/', 'overlays', overlays)):
        for relative in relatives:
            files[prefix + relative.as_posix()] = calculators.parent / folder / relative
    for name, path in files.items():
        if not isinstance(path, bytes) and not path.is_file():
            raise ValueError(f'Missing release file: {name} ({path})')
    return files


def qt_notices():
    """The Qt notices every package carries (Qt is linked dynamically and unmodified)."""
    if not LGPL.is_file():
        raise ValueError('The system has no LGPL-3 text at ' + str(LGPL))
    notice = (
        'Nonpareil+ for Linux uses Qt 6 (QtCore, QtGui, QtWidgets, QtNetwork and QtMultimedia, including\n'
        'the Qt GStreamer plugin in the AppImage) under the GNU Lesser General Public License, version 3\n'
        '(LICENSES/Qt-LGPL-3.0.txt; it refers to the GNU GPL version 3, LICENSES/GPL-3.0.txt).\n'
        'Copyright (C) The Qt Company Ltd. and other contributors.\n\n'
        'Qt is linked as shared libraries and is not modified. You may replace the Qt libraries with\n'
        'another build of the same major version (in the .deb they are the system packages; in the\n'
        'AppImage they are the files in usr/lib and usr/plugins, which can be swapped in an extracted copy:\n'
        'run the AppImage with --appimage-extract, replace the files, run AppRun).\n'
        'The source of Qt is at https://download.qt.io/official_releases/qt/ and, for the exact build\n'
        'bundled in an AppImage, in the source package named in LICENSES/Qt-bundled-copyright/ (the\n'
        'distribution package copyright files are included there as shipped).\n')
    return {'LICENSES/Qt-LGPL-3.0.txt': LGPL.read_bytes(), 'Qt-notice.txt': notice.encode()}


def appimage_notices():
    """What the AppImage adds for the runtime inside it: its MIT license (the repository's exact copy) and a
    note naming what the runtime itself contains (it prints the same list with --appimage-help) and its source."""
    note = (
        'This AppImage starts with the AppImage type2-runtime, release ' + RUNTIME_TAG + ' (MIT, see\n'
        'LICENSES/AppImage-type2-runtime-MIT.txt). The runtime is statically linked with musl libc, libfuse\n'
        '(LGPL-2), squashfuse, libzstd and zlib, each under its own license, which the runtime lists itself.\n'
        'Its source and build are at https://github.com/AppImage/type2-runtime/tree/' + RUNTIME_TAG + '\n'
        '(the file is ' + RUNTIME_URL + ', SHA-256 ' + RUNTIME_SHA256 + ').\n')
    return {'LICENSES/AppImage-type2-runtime-MIT.txt': (ROOT / 'LICENSES/AppImage-type2-runtime-MIT.txt').read_bytes(),
            'AppImage-notice.txt': note.encode()}


ICON_SIZES = (16, 22, 24, 32, 36, 48, 64, 72, 96, 128, 192, 256, 512)


def install_icons(root, epochs, appimage=False):
    """Install the same drawings Qt embeds. Keep each PNG's own Git time."""
    stamps = {}
    for size in ICON_SIZES:
        source = f'native/icons/{size}.png'
        name = f'usr/share/icons/hicolor/{size}x{size}/apps/{PROGRAM}.png'
        target = root / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / source, target)
        stamps[name] = epochs[source]
    if appimage:
        name = f'{PROGRAM}.png'
        source = f'native/icons/{max(ICON_SIZES)}.png'
        shutil.copyfile(ROOT / source, root / name)
        (root / '.DirIcon').symlink_to(name)
        stamps[name] = stamps['.DirIcon'] = epochs[source]
    return stamps


def desktop_entry(exec_line):
    return ('[Desktop Entry]\nType=Application\nName=Nonpareil+\n'
            'GenericName=HP calculator emulator\n'
            'Comment=An emulator for pre-Saturn HP calculators\n'
            f'Exec={exec_line} %f\nIcon={PROGRAM}\nTerminal=false\nCategories=Utility;Calculator;Education;\n'
            f'MimeType={";".join(MIME_TYPES)};\nKeywords=HP;calculator;emulator;RPN;\n').encode()


# The file types the program opens (a state, a calculator skin, a configuration), declared for the desktop's shared MIME database so a file
# manager offers Open With Nonpareil+. A skin's .kml is also what other programs use (Google Earth's markup): the glob has a lower weight than
# theirs, so it never takes over their files, and an explicit Open With still lists this program.
MIME_TYPES = ('application/x-nonpareil-state', 'application/x-nonpareil-skin', 'application/x-nonpareil-configuration')


def mime_packages():
    return '''<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="application/x-nonpareil-state">
    <comment>Nonpareil+ calculator state</comment>
    <glob pattern="*.nst"/>
  </mime-type>
  <mime-type type="application/x-nonpareil-skin">
    <comment>Nonpareil+ calculator skin</comment>
    <sub-class-of type="application/xml"/>
    <glob pattern="*.kml" weight="40"/>
  </mime-type>
  <mime-type type="application/x-nonpareil-configuration">
    <comment>Nonpareil+ calculator configuration</comment>
    <glob pattern="*.lod"/>
  </mime-type>
</mime-info>
'''.encode()


def package_time(source=ROOT):
    """The time of the packages themselves: SOURCE_DATE_EPOCH, else that of the commit."""
    given = os.environ.get('SOURCE_DATE_EPOCH')
    return int(given or subprocess.run(['git', '-C', str(source), 'log', '-1', '--format=%ct'], check=True,
                                       capture_output=True, text=True).stdout)


def system_time(path):
    """The time a file of the distribution has in its package: dpkg keeps it."""
    return int(Path(path).stat().st_mtime)


def payload_times(files, times):
    """{name: time} of the payload's files."""
    lgpl = 'LICENSES/Qt-LGPL-3.0.txt'
    stamps = times.files([name for name in files if name != lgpl], 'linux')
    return {**stamps, lgpl: system_time(LGPL)} if lgpl in files else stamps


def finish(tree, stamps):
    """Give every file and link in the tree its time, {path in the tree: time}, and every folder the newest in it.
    A file without a time is an error. Everybody can read what is in the tree, whatever the umask here."""
    folders = {}
    for path in tree.rglob('*'):
        if path.is_dir() and not path.is_symlink():
            continue
        when = stamps[path.relative_to(tree).as_posix()]
        os.utime(path, (when, when), follow_symlinks=False)
        if not path.is_symlink():
            path.chmod(0o755 if path.stat().st_mode & 0o100 else 0o644)
        for folder in path.parents:
            folders[folder] = max(folders.get(folder, when), when)
            if folder == tree:
                break
    for folder, when in folders.items():
        folder.chmod(0o755)
        os.utime(folder, (when, when))


def write_tree(files, destination):
    for name, source in sorted(files.items()):
        target = destination / name
        target.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(source, bytes):
            target.write_bytes(source)
        else:
            shutil.copyfile(source, target)
        if name == PROGRAM:
            target.chmod(0o755)


# Qt runs natively on a Wayland session only with the Wayland platform plugin; on the distributions it is its own
# package, which apt installs with the program unless recommends are turned off.
RECOMMENDS = 'qt6-wayland'


def deb_control(version, size_kb, depends=DEPENDS):
    return (f'Package: {PROGRAM}\nVersion: {version}\nSection: otherosfs\nPriority: optional\nArchitecture: amd64\n'
            f'Depends: {depends}\nRecommends: {RECOMMENDS}\nInstalled-Size: {size_kb}\nMaintainer: Nonpareil+ project <noreply@example.invalid>\n'
            'Description: HP calculator emulator\n'
            ' Nonpareil+ emulates pre-Saturn HP calculators (the HP-35, the Voyagers, the HP-41 and\n'
            ' others) at the microcode level, with their original faces.\n').encode()


def deb_copyright(source):
    return ('Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/\n'
            f'Upstream-Name: Nonpareil+\n\nFiles: *\nCopyright: see /usr/lib/{PROGRAM}/COPYING and /usr/lib/{PROGRAM}/CREDITS\n'
            f'License: GPL-3\n The complete terms of each licence in this package are in /usr/lib/{PROGRAM}/LICENSES/;\n'
            f' Qt is used under the LGPL-3 (/usr/lib/{PROGRAM}/Qt-notice.txt).\n').encode()


def build_deb(files, stamps, epochs, version, output, work, when, depends=None):
    """stamps: the time of each of the files; epochs: that of each tracked file, for what is made here."""
    program = files[PROGRAM]
    if depends is None:   # from the program's real link list (a fixture that is no ELF file gets the full set)
        is_elf = not isinstance(program, bytes) and Path(program).read_bytes()[:4] == b'\x7fELF'
        depends = depends_for(needed_libraries(program)) if is_elf else DEPENDS
    root = work / 'deb'
    lib = root / 'usr/lib' / PROGRAM
    write_tree(files, lib)
    (root / 'usr/bin').mkdir(parents=True)
    os.symlink(f'../lib/{PROGRAM}/{PROGRAM}', root / 'usr/bin' / PROGRAM)
    apps = root / 'usr/share/applications'
    apps.mkdir(parents=True)
    (apps / f'{PROGRAM}.desktop').write_bytes(desktop_entry(PROGRAM))
    mime = root / 'usr/share/mime/packages'
    mime.mkdir(parents=True)
    (mime / f'{PROGRAM}.xml').write_bytes(mime_packages())
    icons = install_icons(root, epochs)
    doc = root / 'usr/share/doc' / PROGRAM
    doc.mkdir(parents=True)
    (doc / 'copyright').write_bytes(deb_copyright(ROOT))
    changes = ROOT / 'CHANGELOG.md'
    if changes.is_file():
        with gzip.GzipFile(doc / 'changelog.gz', 'wb', mtime=0) as handle:
            handle.write(changes.read_bytes())
    size_kb = sum(p.stat().st_size for p in root.rglob('*') if p.is_file() and not p.is_symlink()) // 1024
    control = root / 'DEBIAN/control'
    control.parent.mkdir()
    control.write_bytes(deb_control(version, size_kb, depends))
    deb = output / f'{PROGRAM}-{version}-amd64.deb'
    made = {f'usr/lib/{PROGRAM}/{name}': stamp for name, stamp in stamps.items()}
    made.update(icons)
    for name in (f'usr/bin/{PROGRAM}', f'usr/share/applications/{PROGRAM}.desktop',
                 f'usr/share/mime/packages/{PROGRAM}.xml', f'usr/share/doc/{PROGRAM}/copyright'):
        made[name] = epochs[SCRIPT]
    made['DEBIAN/control'] = max(epochs[SCRIPT], epochs['VERSION'])
    if changes.is_file():
        made[f'usr/share/doc/{PROGRAM}/changelog.gz'] = epochs['CHANGELOG.md']
    finish(root, made)
    # dpkg-deb gives the package this time, and cuts the time of any newer file to it: none may be newer.
    when = max(when, *made.values())
    subprocess.run(['fakeroot', 'dpkg-deb', '--root-owner-group', '-Zxz', '--build', str(root), str(deb)], check=True,
                   stdout=subprocess.DEVNULL, env={**os.environ, 'SOURCE_DATE_EPOCH': str(when)})
    return deb


def needed(path, environment):
    """Shared libraries `path` needs, {soname: file}, from the dynamic loader."""
    result = {}
    text = subprocess.run(['ldd', str(path)], capture_output=True, text=True, env=environment).stdout
    for line in text.splitlines():
        match = re.match(r'\s*(\S+) => (/\S+)', line)
        if match:
            result[match.group(1)] = Path(match.group(2))
        if '=> not found' in line:
            raise ValueError(f'{path} needs {line.strip()}')
    return result


def bundled_copyrights(libs):
    """{archive name: path}: the copyright file of every distribution package a bundled library came from."""
    names = {}
    for lib in libs:
        lib = Path(lib)
        # ldd names the file by its /lib path, the package database by its /usr/lib path (or the versioned file).
        candidates = [lib, Path('/usr') / str(lib).lstrip('/'), lib.resolve()]
        for candidate in candidates:
            out = subprocess.run(['dpkg', '-S', str(candidate)], capture_output=True, text=True).stdout
            if out:
                names[out.split(':')[0]] = lib
                break
        else:
            raise ValueError(f'No distribution package owns the bundled library {lib}; its copyright is unknown')
    result = {}
    for package in sorted(names):
        copyright = Path('/usr/share/doc') / package / 'copyright'
        if not copyright.is_file():
            raise ValueError(f'Missing copyright for {package}: {copyright}')
        result[f'LICENSES/Qt-bundled-copyright/{package}.txt'] = copyright
    return result


def wayland_missing(platform_plugins, libs):
    """What an AppImage needs to run natively on Wayland and lacks: a Wayland platform plugin and Qt's client library."""
    missing = []
    if not any(name.startswith('libqwayland') for name in platform_plugins):
        missing.append('the Wayland platform plugin')
    if 'libQt6WaylandClient.so.6' not in libs:
        missing.append('libQt6WaylandClient.so.6')
    return ', '.join(missing)


def appimage_plugins(qt_plugins):
    # Raw PCM does not use a codec. Ship just the Qt GStreamer backend, even if
    # the distribution installs its FFmpeg backend alongside it.
    audio = qt_plugins / 'multimedia' / 'libgstreamermediaplugin.so'
    if not audio.is_file():
        raise ValueError(f'Missing Qt Multimedia plugin: {audio}')
    plugin_files = [('multimedia', audio)]
    for folder in QT_PLUGINS:
        for plugin in sorted((qt_plugins / folder).glob('*.so')) if (qt_plugins / folder).is_dir() else []:
            if folder == 'platforms' and plugin.name not in ('libqxcb.so', 'libqoffscreen.so', 'libqwayland-egl.so',
                                                             'libqwayland-generic.so'):
                continue
            plugin_files.append((folder, plugin))
    return plugin_files


def build_appdir(files, stamps, epochs, version, output, work, qt_plugins):
    app = work / 'AppDir'
    base = app / 'usr/lib' / PROGRAM
    write_tree(files, base)
    (app / 'usr/bin').mkdir(parents=True)
    os.symlink(f'../lib/{PROGRAM}/{PROGRAM}', app / 'usr/bin' / PROGRAM)
    qt_lib = app / 'usr/lib'
    environment = dict(os.environ)
    made = {f'usr/lib/{PROGRAM}/{name}': stamp for name, stamp in stamps.items()}
    plugin_files = appimage_plugins(qt_plugins)
    # ldd lists every library a file needs, transitively. A library the system keeps (the sound client, the
    # C library) brings its own needs with it; those stay the system's too, so bundled and system libraries
    # never mix inside one dependency tree.
    wanted = {}
    system = set()
    for item in [Path(files[PROGRAM])] + [plugin for _, plugin in plugin_files]:
        for soname, path in needed(item, environment).items():
            if SYSTEM_LIBS.match(soname):
                system.add(soname)
                for inner in needed(path, environment):
                    system.add(inner)
            else:
                wanted[soname] = path
    libs = {soname: path for soname, path in wanted.items() if soname not in system}
    for soname, path in sorted(libs.items()):
        shutil.copyfile(path.resolve(), qt_lib / soname)
        (qt_lib / soname).chmod(0o644)
        made[f'usr/lib/{soname}'] = system_time(path)
    for folder, plugin in plugin_files:
        target = app / 'usr/plugins' / folder / plugin.name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(plugin, target)
        target.chmod(0o644)
        made[f'usr/plugins/{folder}/{plugin.name}'] = system_time(plugin)
    # A Wayland session runs the program natively only if the Wayland platform plugin and its library are in the package.
    missing = wayland_missing([plugin.name for folder, plugin in plugin_files if folder == 'platforms'], libs)
    if missing:
        raise ValueError(f'The AppImage would not run natively on Wayland: {missing} missing')
    if 'libQt6Multimedia.so.6' not in libs:
        raise ValueError('The AppImage needs libQt6Multimedia.so.6')
    copyrights = bundled_copyrights([*libs.values(), *(plugin for _, plugin in plugin_files)])
    write_tree(copyrights, base)
    made.update({f'usr/lib/{PROGRAM}/{name}': system_time(path) for name, path in copyrights.items()})
    run = ('#!/bin/sh\nHERE="$(dirname "$(readlink -f "$0")")"\n'
           'export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\n'
           'export QT_PLUGIN_PATH="$HERE/usr/plugins"\n'
           f'exec "$HERE/usr/lib/{PROGRAM}/{PROGRAM}" "$@"\n')
    (app / 'AppRun').write_text(run)
    (app / 'AppRun').chmod(0o755)
    (app / f'{PROGRAM}.desktop').write_bytes(desktop_entry(PROGRAM))
    (app / 'usr/share/mime/packages').mkdir(parents=True, exist_ok=True)
    (app / 'usr/share/mime/packages' / f'{PROGRAM}.xml').write_bytes(mime_packages())
    made.update(install_icons(app, epochs, appimage=True))
    for name in ('AppRun', f'{PROGRAM}.desktop', f'usr/bin/{PROGRAM}', f'usr/share/mime/packages/{PROGRAM}.xml'):
        made[name] = epochs[SCRIPT]
    finish(app, made)
    tar_path = output / f'{PROGRAM}-{version}-linux-x86_64.AppDir.tar'
    with tarfile.open(tar_path, 'w', format=tarfile.PAX_FORMAT) as archive:
        for path in sorted(app.rglob('*')):
            info = archive.gettarinfo(str(path), arcname='AppDir/' + path.relative_to(app).as_posix())
            info.uid = info.gid = 0
            info.uname = info.gname = 'root'
            info.mtime = int(info.mtime)
            if path.is_file() and not path.is_symlink():
                with open(path, 'rb') as handle:
                    archive.addfile(info, handle)
            else:
                archive.addfile(info)
    return app, tar_path


def check_runtime(runtime):
    """The runtime's bytes, refused unless they are the pinned release's file."""
    data = Path(runtime).read_bytes()
    if hashlib.sha256(data).hexdigest() != RUNTIME_SHA256:
        raise ValueError(f'{runtime} is not the pinned AppImage runtime {RUNTIME_TAG} (SHA-256 differs)')
    if data[:4] != b'\x7fELF':
        raise ValueError(f'{runtime} is not an ELF file')
    return data


def build_appimage(app, version, output, runtime, when):
    data = check_runtime(runtime)
    squash = output / 'appdir.squashfs'
    if squash.exists():
        squash.unlink()
    # With SOURCE_DATE_EPOCH mksquashfs would give every newer file that time (an Ubuntu library can be newer).
    subprocess.run(['mksquashfs', str(app), str(squash), '-root-owned', '-noappend', '-comp', 'zstd', '-Xcompression-level',
                    '19', '-quiet', '-mkfs-time', str(when)], check=True, stdout=subprocess.DEVNULL,
                   env={name: value for name, value in os.environ.items() if name != 'SOURCE_DATE_EPOCH'})
    image = output / f'{PROGRAM}-{version}-x86_64.AppImage'
    image.write_bytes(data + squash.read_bytes())
    image.chmod(0o755)
    squash.unlink()
    return image


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--exe', type=Path, required=True, help='the built nonpareil-plus')
    parser.add_argument('--calculators', type=Path, default=ROOT / 'build/all-calculators')
    parser.add_argument('--output-dir', type=Path, default=ROOT / 'dist')
    parser.add_argument('--qt-plugins', type=Path, default=Path('/usr/lib/x86_64-linux-gnu/qt6/plugins'))
    parser.add_argument('--appimage-runtime', type=Path, help=f'runtime-x86_64 of type2-runtime {RUNTIME_TAG}')
    parser.add_argument('--skip-appdir', action='store_true')
    args = parser.parse_args()
    version, when = release_version(ROOT), package_time()
    files, times = payload(args.exe, args.calculators), PackageTimes(ROOT)
    stamps = payload_times(files, times)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='np-linux-') as tmp:
        work = Path(tmp)
        print('deb:', build_deb(files, stamps, times.epochs, version, args.output_dir, work, when))
        if args.appimage_runtime:
            check_runtime(args.appimage_runtime)   # refuse before any work
        if not args.skip_appdir:
            if args.appimage_runtime:
                files = {**files, **appimage_notices()}
                stamps = payload_times(files, times)
            app, tar_path = build_appdir(files, stamps, times.epochs, version, args.output_dir, work, args.qt_plugins)
            print('AppDir:', tar_path)
            if args.appimage_runtime:
                print('AppImage:', build_appimage(app, version, args.output_dir, args.appimage_runtime, when))


if __name__ == '__main__':
    main()
