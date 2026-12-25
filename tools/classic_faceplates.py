#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build Classic Nonpareil from the checksum-pinned 0.78 and upstream artwork."""
import argparse
from contextlib import ExitStack
import hashlib
import io
import json
from pathlib import Path
import re
import shutil
import tarfile
import tempfile
import xml.etree.ElementTree as ET
import urllib.request
from faceplate_pac import package

from PIL import Image, ImageChops

URL = 'https://www.hpcalc.org/other/pc/nonpareil-0.78.tar.gz'
SHA256 = '9f2ff73d1c3bd3f43f34be8446905b0971e1c2b58f1bcab28d1bf907df58fbd5'
TITLE = 'Classic Nonpareil'
# The Android companion app's name, in the launcher and Settings.
APP_LABEL = 'Nonpareil+ Classic Faceplates'
UPSTREAM = 'https://github.com/brouhaha/nonpareil'
REVISION = 'c347bc1ab20170c253512042f7aac0d952f304ea'
UPSTREAM_URL = f'https://codeload.github.com/brouhaha/nonpareil/tar.gz/{REVISION}'
UPSTREAM_SHA256 = 'ed9ce91f647e6f53c7c7193aae8bfa0542846673394a0b0fed67b115cdf619be'


def bundled_input(directory, name):
    """Check the minimal copies copied from the verified upstream releases."""
    root = Path(__file__).resolve().parents[1]
    expected = root / 'upstream' / name
    if directory.resolve() != expected or not (root / 'UPSTREAM-SHA256.json').is_file():
        raise ValueError(f'{directory}: use the pinned upstream archive or a Classic source ZIP')
    hashes = json.loads((root / 'UPSTREAM-SHA256.json').read_text())
    actual = {p.relative_to(root).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
              for p in expected.rglob('*') if p.is_file()}
    wanted = {path: digest for path, digest in hashes.items() if path.startswith(f'upstream/{name}/')}
    if not wanted or wanted != actual:
        raise ValueError(f'{directory}: contents differ from the source ZIP manifest')


def gpl3(kml):
    """Nonpareil's notices that name GPL version 2 name version 3 (confirmed by Eric Smith)."""
    lines = ('under the terms of the GNU General Public License version 3 as',
             'published by the Free Software Foundation.  Note that permission is NOT',
             'granted to redistribute or modify Nonpareil under the terms of any other',
             'version, earlier or later, of the General Public License.')
    out = re.sub(r'(?ms)^(#[ \t]*)under the terms of the GNU General Public License,? version 2\b.*?'
                  r'any later version of the General Public License\.',
                  lambda match: '\n'.join(match[1] + line for line in lines), kml)
    if re.search(r'General Public License,?\s+(?:#\s*)?version 2\b', out):
        raise ValueError('a KML notice still names GPL version 2; its wording is not one gpl3() knows')
    return out


def compose_face(layout, dest, save_input=lambda path: None):
    # The pinned NUI builder searches from the model directory up to nui/.
    def asset(name):
        for directory in (layout.parent, layout.parents[1], layout.parents[2]):
            path = directory / name
            if path.is_file():
                save_input(path)
                return path
        raise FileNotFoundError(name)

    save_input(layout)
    kml = layout.read_text()
    image_line = re.search(r'(?m)^\s*image "([^"]+)"', kml)
    face = Image.open(asset(image_line[1])).convert('RGBA')
    # All background blocks in these 13 faces start at the image origin.
    background = re.search(r'(?ms)^background\s+(?:offset 0 0\s+)?size (\d+) (\d+)\s+end', kml)
    if background:
        face = face.crop((0, 0, int(background[1]), int(background[2])))
    kml = kml[:image_line.start(1)] + 'face.png' + kml[image_line.end(1):]
    overlay = re.search(r'(?m)^[ \t]*overlay default image "([^"]+)"\n', kml)
    if overlay:
        # GTK/XRender blends premultiplied 8-bit channels. Rounding source
        # and destination separately matters for the faint HP-10C legends.
        layer = Image.open(asset(overlay[1])).convert('RGBA')
        under = face.convert('RGBa')
        under.paste(Image.new('RGBa', layer.size), (0, 0), layer.getchannel('A'))
        foreground = Image.new('RGBa', face.size)
        foreground.paste(layer.convert('RGBa'), (0, 0))
        face = ImageChops.add(under, foreground).convert('RGBA')
        kml = kml[:overlay.start()] + kml[overlay.end():]

    # csim places the switch widgets before the keys. Keep the position
    # images as well, so changing a switch still changes its appearance.
    for switch in re.finditer(r'(?ms)^switch \d+\n(.*?)^end', kml):
        body = switch[1]
        x, y = re.search(r'offset\s+(\d+)\s+(\d+)', body).groups()
        default = re.search(r'default\s+(\d+)', body)[1]
        sprite = re.search(r'(?m)^\s*position ' + default + r'\s+image "([^"]+)"', body)[1]
        face.alpha_composite(Image.open(asset(sprite)).convert('RGBA'), (int(x), int(y)))

    def button(match):
        sprite = Image.open(asset(match['image'])).convert('RGBA')
        face.alpha_composite(sprite, (int(match['x']), int(match['y'])))
        return f"{match['button']}size {sprite.width} {sprite.height}  offset {match['x']} {match['y']}"

    kml = re.sub(r'(?m)^(?P<button>button\s+-?\d+\s+)image "(?P<image>[^"]+)"\s+'
                 r'offset\s+(?P<x>\d+)\s+(?P<y>\d+)', button, kml)
    kml = kml.replace('\nglobal\n', '\nglobal\n\tlabel "Classic Nonpareil"\n')
    dest.mkdir()
    face.save(dest / 'face.png')
    # The remaining images drive live switches, segments and annunciators.
    active = re.sub(r'(?m)#.*$', '', kml)
    for name in set(re.findall(r'\bimage "([^"]+)"', active)) - {'face.png'}:
        shutil.copyfile(asset(name), dest / name)
    (dest / layout.name).write_text(gpl3(kml))


def add_upstream(archive, scratch, dest, manifest, inputs=None):
    bundled = Path(__file__).resolve().parents[1] / 'upstream/classic'
    if archive is None and bundled.is_dir():
        archive = bundled
    if archive is None:
        archive = scratch / 'upstream.tar.gz'
        urllib.request.urlretrieve(UPSTREAM_URL, archive)
    if archive.is_dir():
        bundled_input(archive, 'classic')
        root = archive
    else:
        if hashlib.sha256(archive.read_bytes()).hexdigest() != UPSTREAM_SHA256:
            raise ValueError('Expected upstream archive from ' + UPSTREAM_URL)
        root = scratch / ('nonpareil-' + REVISION)
        with tarfile.open(archive) as src:
            for member in src:
                name = member.name.removeprefix(root.name + '/')
                if member.isfile() and (name.startswith('nui/') or
                                        name in ('COPYING', 'CREDITS', 'LICENSES/GPL-2.txt')):
                    src.extract(member, scratch, filter='data')

    def save_input(path):
        if inputs is not None:
            target = inputs / 'classic' / path.relative_to(root)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, target)

    existing = {face.attrib['model'] for face in manifest}
    for layout in sorted((root / 'nui').glob('*/*/*.kml')):
        # 15c-192, 35-early and 45-early are firmware choices on their parent.
        if layout.stem in existing or layout.stem in ('15c-192', '35-early', '45-early'):
            continue
        compose_face(layout, dest / (layout.stem + '-classic'), save_input)
        ET.SubElement(manifest, 'face', model=layout.stem)
    # The additional faces keep the notices they were published with.
    for name, source in (('COPYING', 'doc/COPYING-upstream.txt'), ('CREDITS', 'CREDITS')):
        save_input(root / source)
        shutil.copyfile(root / source, dest / (name + '-upstream'))
    save_input(root / 'LICENSES/GPL-2.txt')
    shutil.copyfile(root / 'LICENSES/GPL-2.txt', dest / 'GPL-2.txt')
    shutil.copyfile(Path(__file__).resolve().parents[1] / 'LICENSES/GPL-3.0.txt', dest / 'GPL-3.0.txt')
    with (dest / 'SOURCE.txt').open('a') as f:
        f.write(f'\nAdditional faces from {UPSTREAM}/tree/{REVISION}\n'
                f'{UPSTREAM_URL}\nSHA-256 {UPSTREAM_SHA256}\n'
                'Upstream KML, GPL version 3 (confirmed by Eric Smith), adapted for a flattened face and\n'
                'original key hit areas.\n'
                'Composited original images at the upstream offsets. The KML image credits and\n'
                'CREDITS-upstream identify the artists, including Maciej Bartosiak, Eric Smith\n'
                'and Xavier Théry (HP-67). See COPYING-upstream for upstream licensing details.\n')


def rebase_background(kml):
    """0.78 places buttons, switch positions and the display in photo coordinates."""
    background = re.search(r'(?m)^background\s+offset (\d+) (\d+)\s+size (\d+) (\d+)', kml)
    x, y, width, height = map(int, background.groups())
    if x or y:
        # Segment, annunciator and digit offsets are local to the display.
        absolute = r'(?m)(^(?:(?:background|display)\s+|button [^\n#]*?|[ \t]*position \d+[ \t]+)offset\s+)(\d+)[ \t]+(\d+)'
        kml = re.sub(absolute, lambda m: f'{m[1]}{int(m[2])-x} {int(m[3])-y}', kml)
    return kml, (x, y, x + width, y + height)


def convert(archive, dest, scratch, upstream_archive=None, inputs=None):
    if not archive.is_dir() and hashlib.sha256(archive.read_bytes()).hexdigest() != SHA256:
        raise ValueError('Expected Nonpareil 0.78 from ' + URL)
    dest.mkdir(parents=True)
    manifest = ET.Element('faceplate-pac', version='1', id='classic', title=TITLE)
    with ExitStack() as stack:
        if archive.is_dir():
            bundled_input(archive, 'nonpareil-0.78')
            read_original = lambda name: (archive / name).read_bytes()
            layouts = sorted(p.relative_to(archive).as_posix() for p in (archive / 'kml').glob('*.kml'))
        else:
            src = stack.enter_context(tarfile.open(archive))
            read_original = lambda name: src.extractfile('nonpareil-0.78/' + name).read()
            layouts = sorted(name.removeprefix('nonpareil-0.78/') for name in src.getnames()
                             if name.startswith('nonpareil-0.78/kml/'))

        def read(name):
            data = read_original(name)
            if inputs is not None:
                target = inputs / 'nonpareil-0.78' / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(data)
            return data

        for path in layouts:
            match = re.fullmatch(r'kml/([a-z0-9]+)\.kml', path)
            if not match:
                continue
            model = match[1]
            ET.SubElement(manifest, 'face', model=model)
            folder = dest / (model + '-classic')
            folder.mkdir()
            kml = read('kml/' + model + '.kml').decode('latin1')
            # The current simulator supplies this model's firmware.
            kml = re.sub(r'(?m)^\s*rom "[^"]+"[^\n]*$', '\n\tlabel "Classic Nonpareil"', kml)
            kml, bounds = rebase_background(kml)
            (folder / (model + '.kml')).write_bytes(gpl3(kml).encode('latin1'))
            filename = re.search(r'(?m)^\s*image "([^"]+)"', kml)[1]
            image = folder / filename
            if model in ('11c', '12c', '15c', '16c'):
                # 0.78 image/SConscript: pnmcat -lr base segments, then pnmtopng.
                base = Image.open(io.BytesIO(read('image/' + model + '_base.png'))).convert('RGB')
                segments = Image.open(io.BytesIO(read('image/voyager_segments.png'))).convert('RGB')
                canvas = Image.new('RGB', (base.width + segments.width, base.height))
                canvas.paste(base)
                canvas.paste(segments, (base.width, 0))
                canvas.save(image)
            elif bounds[:2] != (0, 0):
                # Match 0.78 csim.c's background subpixbuf without resampling.
                photo = Image.open(io.BytesIO(read('image/' + filename)))
                photo.crop(bounds).save(image)
            else:
                image.write_bytes(read('image/' + filename))
        for name in ('CREDITS', 'COPYING'):
            (dest / name).write_bytes(read(name))
    (dest / 'SOURCE.txt').write_text(f'Nonpareil 0.78\n{URL}\nSHA-256 {SHA256}\n'
        'KML modifications: replace the ROM directive with the appearance label; translate photo coordinates.\n'
        'Photos cropped at their 0.78 KML background bounds; Voyager graphics joined as in image/SConscript.\n'
        'KML is licensed under GPL version 3 (confirmed by Eric Smith), see GPL-3.0.txt. COPYING is\n'
        'the file as Nonpareil 0.78 had it. See CREDITS\n'
        'for artwork attribution, including the photographs supplied by David Hicks by permission.\n'
        '\nCredits that go with the images and KML files of this pac (CREDITS-upstream repeats them):\n\n'
        'Images of the HP-21, HP-22, HP-25, HP-27, HP-29C, HP-32E, HP-33C,\n'
        'HP-34C, HP-35, HP-37E, HP-38C, HP-45, HP-55, and HP-80 are copyrighted\n'
        'by David Hicks of the Museum of HP Calculators and have been included\n'
        'in this package by his permission:\n'
        '        http://www.hpmuseum.org/\n\n'
        'The 11C, 12C, 15C, 16C, and 41C images are provided by Maciej Bartosiak.\n\n'
        'The 67 image is provided by Xavier Théry.\n\n'
        'Thomas Olesen improved the 41CV KML file for a more realistic display\n'
        '"font" and alpha keyboard mapping.\n')
    add_upstream(upstream_archive, scratch, dest, manifest, inputs)
    ET.indent(manifest)
    ET.ElementTree(manifest).write(dest / 'manifest.xml', encoding='utf-8', xml_declaration=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--upstream-archive', type=Path, help='use a local copy of the pinned GitHub archive')
    parser.add_argument('--source', action='store_true', help='also write the pac source ZIP')
    parser.add_argument('--android-sdk', type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        assets = root / 'assets'
        folder = assets / 'faceplate-pacs/classic'
        inputs = root / 'source-inputs' if args.source else None
        convert(args.archive, folder, root, args.upstream_archive, inputs)
        package(root, args.output, pac='classic', name='nonpareil-faceplates-classic', title=APP_LABEL,
                sdk=args.android_sdk, source=args.source, upstream=inputs)


if __name__ == '__main__':
    main()
