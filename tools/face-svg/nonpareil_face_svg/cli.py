# SPDX-License-Identifier: GPL-2.0-or-later
import argparse
import json
import sys
from pathlib import Path

from .convert import export_face, import_svg, write_meta
from .facefile import FaceError


def main(argv=None):
    ap = argparse.ArgumentParser(prog='nonpareil-face-svg')
    sub = ap.add_subparsers(dest='cmd', required=True)
    e = sub.add_parser('face2svg', help='export a .face as SVG plus a metadata JSON')
    e.add_argument('face', type=Path)
    e.add_argument('-o', '--output', type=Path, help='SVG file (default: beside the face)')
    i = sub.add_parser('svg2face', help='import an SVG (with its metadata) as a .face')
    i.add_argument('svg', type=Path)
    i.add_argument('--meta', type=Path, help='metadata JSON (default: NAME.npface.json beside the SVG)')
    i.add_argument('-o', '--output', type=Path)
    pv = sub.add_parser('preview', help='draw a face stretched to a window size, as SVG')
    pv.add_argument('input', type=Path, help='a .face file (or an SVG with its metadata next to it)')
    pv.add_argument('--size', required=True, help='WxH, in pixels')
    pv.add_argument('-o', '--output', type=Path)
    a = ap.parse_args(argv)
    try:
        if a.cmd == 'preview':
            from .stretch import stretch_face
            w, h = (int(v) for v in a.size.lower().split('x'))
            if a.input.suffix == '.svg':
                meta = json.loads(a.input.with_suffix('.npface.json').read_text(encoding='utf-8'))
                face = import_svg(a.input.read_text(encoding='utf-8'), meta)
            else:
                face = a.input.read_text(encoding='utf-8')
            stretched, _ = stretch_face(face, w, h)
            svg, _ = export_face(stretched)
            out = a.output or a.input.with_name('%s-%dx%d.svg' % (a.input.stem, w, h))
            out.write_text(svg, encoding='utf-8')
            print('wrote', out)
        elif a.cmd == 'face2svg':
            out = a.output or a.face.with_suffix('.svg')
            svg, meta = export_face(a.face.read_text(encoding='utf-8'))
            out.write_text(svg, encoding='utf-8')
            out.with_suffix('.npface.json').write_text(write_meta(meta), encoding='utf-8')
            print('wrote', out, 'and', out.with_suffix('.npface.json'))
        else:
            meta_path = a.meta or a.svg.with_suffix('.npface.json')
            meta = json.loads(meta_path.read_text(encoding='utf-8'))
            out = a.output or a.svg.with_suffix('.face')
            out.write_text(import_svg(a.svg.read_text(encoding='utf-8'), meta), encoding='utf-8')
            print('wrote', out)
    except FaceError as error:
        sys.exit('error: %s' % error)


if __name__ == '__main__':
    main()
