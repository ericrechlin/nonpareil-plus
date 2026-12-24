# SPDX-License-Identifier: GPL-2.0-or-later
"""Write the source ZIP accompanying an individual faceplate pac."""
import hashlib
import json
from pathlib import Path
import re

from package_times import PackageTimes
from prepare_all import generator_scripts
from release_notices import CLASSIC_UPSTREAM, pac_sources, verify_archive
from release_zip import write_zip
from source_policy import tracked

ROOT = Path(__file__).resolve().parents[1]

COMMANDS = {
    'classic': 'python3 tools/classic_faceplates.py upstream/nonpareil-0.78 dist',
    'photo': 'python3 tools/photo_faceplates.py dist',
}


# Fonts, art, layouts and scripts that only the other faces and the app use: the Photo build
# reads none.
PHOTO_UNNEEDED = {
    'tools/overlay_library.py', 'pacs/adaptive/voyager-ce-wordmark.svg.gz',
    'nui/classic/35/35-early.kml', 'nui/classic/45/45-early.kml',
    'nui/voyager/15c-192/15c-192.kml', 'nui/voyager/16c/16c-extended.kml',
    'third_party/fonts/HP16C.ttf', 'third_party/jost/Jost[wght].ttf',
    'third_party/jost/README.md', 'third_party/jost/SHA256SUMS',
    *(f'third_party/emblems/hp-emblem-{series}.svg' for series in ('card', 'classic', 'spice', 'voyager')),
}

# The Photo build reads the upright Default faces, in their default variants, and the fonts of the
# annunciators it draws (Voyager, HP-41, HP-75C): not the turned faces, the variants, the skin
# layouts and the other fonts.
PHOTO_UNNEEDED_SOURCES = re.compile(
    r'pacs/adaptive/(faces/(manifest\.xml|.*\.kml|\w+-adaptive/\w+-.*\.face'
    r'|\w+-adaptive/Nonpareil(?!Heros-(Book|Medium-41|Bold-75c)).*\.ttf)|measurements(-41c)?\.md)')

# The license texts of what the Photo source ZIP holds: the code and layouts (GPL), TeX Gyre
# Heros (GUST, LPPL), the Jost subset (OFL) and DejaVu, whose notice the pac carries.
PHOTO_LICENSES = {f'LICENSES/{name}' for name in (
    'GPL-2.txt', 'GPL-3.0.txt', 'GUST-FONT-LICENSE.txt', 'LPPL-1.3c.txt', 'OFL-1.1.txt',
    'DejaVu-Bitstream-Vera.txt')}


def tracked_inputs(pac):
    scripts = {path.relative_to(ROOT).as_posix() for path in generator_scripts(
        [f'{pac}_faceplates.py'], exclude=('faceplate_sources', 'package_times'))}
    common = {'COPYING', 'CREDITS', 'tools/data/faceplate-pac-versions.txt', *pac_sources(pac).values()}
    for mode, name in tracked():
        if pac == 'photo' and (name in PHOTO_UNNEEDED or PHOTO_UNNEEDED_SOURCES.fullmatch(name)
                               or name.startswith('LICENSES/') and name not in PHOTO_LICENSES):
            continue
        if name in scripts or name in common or name.startswith('LICENSES/'):
            yield mode, name
        elif pac == 'photo' and name.startswith('nui/') and name.endswith('.kml'):
            yield mode, name
        elif pac == 'photo' and (name.startswith(('pacs/adaptive/',
                                                 'third_party/tex-gyre-heros/', 'third_party/jost/',
                                                 'third_party/emblems/', 'third_party/fonts/',
                                                 'tools/data/photo-', 'upstream/photos/'))):
            yield mode, name


def sized_keys(layout):
    """A stock layout with each key picture replaced by its size. The Photo build takes only
    the size from the Classic key pictures, so its source needs none of them."""
    from PIL import Image
    from photo_faceplates import KML_BUTTON, resolve_asset

    def sized(button):
        if not button[2]:
            return button[0]
        with Image.open(resolve_asset(layout, button[2])) as picture:
            width, height = picture.size
        return button[0].replace(f'image "{button[2]}"', f'size {width} {height}')

    return KML_BUTTON.sub(sized, layout.read_bytes().decode('latin1')).encode('latin1')


def source_files(pac):
    """(git mode, name, contents) of each file the source ZIP takes from the repository; the
    contents are the file itself or, where the ZIP's differ, the bytes."""
    for mode, name in tracked_inputs(pac):
        path = ROOT / name
        if pac == 'photo' and name.startswith('nui/') and name.endswith('.kml'):
            path = sized_keys(path)
        yield mode, name, path


def package_sources(output, pac, runtime_files, upstream):
    times = PackageTimes()
    prefix = output.stem + '/'
    files, stamps, executables = {}, {}, set()

    def add(name, payload, epoch):
        files[prefix + name] = payload
        stamps[prefix + name] = epoch

    for mode, name, contents in source_files(pac):
        add(name, contents, times.epochs[name])
        if mode == '100755':
            executables.add(prefix + name)
    epoch = max(stamps.values())
    if upstream is not None:
        checksums = {}
        for path in sorted(upstream.rglob('*')):
            if path.is_file():
                name = 'upstream/' + path.relative_to(upstream).as_posix()
                data = path.read_bytes()
                checksums[name] = hashlib.sha256(data).hexdigest()
                tracked_file = files.get(prefix + name)
                if tracked_file is None:
                    add(name, path, epoch)
                elif data != (tracked_file if isinstance(tracked_file, bytes) else tracked_file.read_bytes()):
                    raise ValueError(f'{name}: the build used another file than the one in the repository')
        add('UPSTREAM-SHA256.json', (json.dumps(checksums, indent=2) + '\n').encode(), epoch)
    asset_times = times.files([*runtime_files, 'AndroidManifest.xml', 'resources.arsc'], pac)
    add('pac-timestamps.json', (json.dumps({'pac': pac, 'files': asset_times}, sort_keys=True) + '\n').encode(), epoch)
    add('README.md', (
        f'# {pac.title()} faceplate pac source\n\n'
        f'From this directory, run:\n\n'
        f'```sh\n{COMMANDS[pac]}\n```\n\n'
        'Use Python 3.12 or newer. Classic and Photo use Pillow. Photo also uses fontTools '
        'and NumPy. Add `--android-sdk PATH` to build the companion APK, unsigned: '
        'sign it with your own key (`apksigner`) to install it. Upstream art and layouts used by the build are included where '
        'applicable. See the notices in the source files and the licence texts.\n'
        + ('\nThe layouts under `nui/` give the size of each key where the Nonpareil+ '
           'repository names a picture of it: the build uses nothing else of those pictures. '
           'Of the Default faces, whose digits and displays the Photo faces take, this has only '
           'the upright ones.\n'
           if pac == 'photo' else '')
    ).encode(), epoch)
    write_zip(output, files, kind=f'{pac}-source', stamps=stamps, executables=executables)
    expected = {name: ROOT / name for name in pac_sources(pac).values()}
    if pac == 'classic':
        expected.update({'upstream/' + name: upstream / name for name in CLASSIC_UPSTREAM.values()})
    verify_archive(output, expected, prefix)
