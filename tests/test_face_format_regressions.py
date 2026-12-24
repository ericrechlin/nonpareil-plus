#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise face-format semantics through native paint and SVG import/export."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
SVG = ROOT / 'tools/face-svg'
sys.path.insert(0, str(SVG))
from nonpareil_face_svg.compare import difference
from nonpareil_face_svg.convert import export_face, import_svg
from nonpareil_face_svg.facefile import FaceError

NS = '{http://www.w3.org/2000/svg}'


def paint(exe, directory, design, shape, size):
    font = ROOT / 'pacs/adaptive/faces/15c-adaptive/NonpareilHeros-15c.ttf'  # any Heros subset
    shutil.copyfile(font, directory / font.name)
    face = directory / 'test.face'
    face.write_text(f'''face 1
size {design[0]} {design[1]}
font regular "{font.name}"
color white #ffffff
color black #000000
background white
key 1 0 0 16 16
display 16 0 48 32 white black
digits 1 16 0 16 16
segment a 0 0 16 0 8 8
{shape}
''')
    pixels = directory / 'out.bgra'
    subprocess.run([exe, 'paint', face, pixels, *map(str, size)], check=True, capture_output=True)
    return pixels.read_bytes()


def run(case, exe, directory):
    if case == 'transparent-stop':
        data = paint(exe, directory, (100, 100), 'rect 0 0 100 100 gradient #000000 #00000000', (100, 100))
        sample = data[4 * (50 * 100 + 50)]
        print(f'Black fading to transparent on white: center channel {sample} (expected 127..130)')
        return 127 <= sample <= 130

    if case == 'wide-path':
        design, size = (4096, 512), (512, 64)
        rect = paint(exe, directory, design, 'rect 0 0 4096 512 fill #000000', size)
        path = paint(exe, directory, design, 'path #000000 M 0 0 L 4096 0 L 4096 512 L 0 512', size)
        offset = 4 * (32 * 512 + 256)
        print(f'Center of the same filled box: rect {rect[offset]}, path {path[offset]} (expected both black)')
        return rect[offset] == path[offset] == 0

    if case == 'literal-colour':
        shape = 'rect 10 10 50 50 fill #123456'
        data = paint(exe, directory, (100, 100), shape, (100, 100))
        pos = 4 * (20 * 100 + 20)
        if data[pos:pos + 3] != bytes.fromhex('563412'):
            raise RuntimeError('native paint did not draw the control')
        try:
            svg, _ = export_face((directory / 'test.face').read_text())
        except FaceError as error:
            print(f'Native drew #123456; face2svg failed: {error}')
            return False
        return any(el.get('fill') == '#123456' for el in ET.fromstring(svg))

    if case == 'comparison-edges':
        width, height = 566, 350  # HP-15C design size
        native = bytes([0, 0, 0, 255]) * width * height
        edited = bytearray(native)
        changed = 0
        for y in range(height):
            for x in range(width):
                if x >= 560 or y >= 344:
                    pos = 4 * (y * width + x)
                    edited[pos:pos + 3] = b'\xff\xff\xff'
                    changed += 1
        mean, over = difference(native, edited, width, height)
        print(f'{changed} black pixels replaced with white; mean difference {mean:g}, fraction over 40 {over:g}')
        return mean > 0 and over > 0

    # Re-export the imported face and inspect the actual paint, allowing the
    # importer to choose any new palette or gradient name.
    fixture = (SVG / 'tests/fixtures/mini.face').read_text()
    svg, meta = export_face(fixture)
    root = ET.fromstring(svg)
    if case == 'gradient-edit':
        ident = 'g-top-bottom'
        stop = root.find(f".//{NS}linearGradient[@id='{ident}']/{NS}stop")
        stop.set('stop-color', '#123456')
    elif case == 'inline-edit':
        root.find(f"{NS}line[@x1='10']").set('style', 'stroke:#123456')
    else:
        raise ValueError(case)
    back = import_svg(ET.tostring(root, encoding='unicode'), meta)
    result = ET.fromstring(export_face(back)[0])
    if case == 'gradient-edit':
        filled = next(el for el in result if (el.get('fill') or '').startswith('url('))
        ident = filled.get('fill')[5:-1]
        actual = result.find(f".//{NS}linearGradient[@id='{ident}']/{NS}stop").get('stop-color')
    else:
        actual = result.find(f"{NS}line[@x1='10']").get('stroke')
    print(f'{case}: edited #123456, after SVG -> face -> SVG {actual}')
    return actual == '#123456'


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('case', choices=['wide-path', 'transparent-stop', 'literal-colour',
                                    'gradient-edit', 'inline-edit', 'comparison-edges'])
    p.add_argument('face_test', type=Path)
    args = p.parse_args()
    exe = args.face_test.resolve()
    with tempfile.TemporaryDirectory(dir=exe.parent) as d:
        sys.exit(0 if run(args.case, exe, Path(d)) else 1)
