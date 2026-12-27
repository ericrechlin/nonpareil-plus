#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write the macOS icon set from native/macos/icon.png.

    python3 tools/macos_iconset.py --out DIR

The master is native/macos/icon.png, a 1024 RGBA icon. Smaller sizes are
downscaled from it and written under DIR as Nonpareil+.iconset, macos_icon.qrc
and Nonpareil+.icns. Those files are build products.
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
MASTER = ROOT / 'native' / 'macos' / 'icon.png'
CANVAS = 1024
# (filename, pixel size)
SIZES = (
    ('icon_16x16.png', 16),
    ('icon_16x16@2x.png', 32),
    ('icon_32x32.png', 32),
    ('icon_32x32@2x.png', 64),
    ('icon_128x128.png', 128),
    ('icon_128x128@2x.png', 256),
    ('icon_256x256.png', 256),
    ('icon_256x256@2x.png', 512),
    ('icon_512x512.png', 512),
    ('icon_512x512@2x.png', 1024),
)


def load_master(source=MASTER):
    image = Image.open(source).convert('RGBA')
    if image.size != (CANVAS, CANVAS):
        raise ValueError(f'{source} is {image.size[0]}x{image.size[1]}, not {CANVAS}x{CANVAS}')
    return image


def write_iconset(master, destination):
    if destination.exists():
        shutil.rmtree(destination)
    destination.mkdir(parents=True)
    for name, size in SIZES:
        frame = master if size == CANVAS else master.resize((size, size), Image.Resampling.LANCZOS)
        frame.save(destination / name, 'PNG')
    return destination


def write_qrc(destination):
    lines = ['<RCC>', '  <qresource prefix="/macos-icon">']
    for name, _size in SIZES:
        lines.append(f'    <file alias="{name}">Nonpareil+.iconset/{name}</file>')
    lines += ['  </qresource>', '</RCC>', '']
    destination.write_text('\n'.join(lines))
    return destination


def write_icns(iconset, icns):
    subprocess.run(['iconutil', '-c', 'icns', str(iconset), '-o', str(icns)], check=True)
    return icns


def generate(out):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    iconset = write_iconset(load_master(), out / 'Nonpareil+.iconset')
    qrc = write_qrc(out / 'macos_icon.qrc')
    icns = write_icns(iconset, out / 'Nonpareil+.icns')
    return iconset, qrc, icns


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--out', type=Path, default=ROOT / 'build' / 'macos-icon',
                        help='directory for the generated iconset, qrc and icns')
    args = parser.parse_args()
    iconset, qrc, icns = generate(args.out)
    print(f'wrote {iconset}')
    print(f'wrote {qrc}')
    print(f'wrote {icns}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
