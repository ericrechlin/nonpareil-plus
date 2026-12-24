#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate and check the geometry of all prepared models, without a GUI.

Usage: test_generated_layout_geometry.py PREPARED_DIRECTORY [OUTPUT]
Copies the stock models to OUTPUT (default: a temporary directory) and writes the variants
beside them, with layouts.json for visual review. PREPARED_DIRECTORY is only read.
Run the native layout-render and layout-models tests on the same directory.
"""
import json
from pathlib import Path
import shutil
import sys
import tempfile
import layouts

# The models with a bitmap face; the 10, 75C and 95C have none.
MODELS = '''01 10c 11c 12c 15c 16c 19c 21 22 25 25c 27 29c 31e 32e 33c 33e 34c 35 37e 38c 38e
    41c 41cv 41cx 45 55 65 67 70 80 91 92 97'''.split()


def check(prepared, root):
    for stock in sorted(prepared.iterdir()):
        if (stock/(stock.name+'.kml')).is_file():
            shutil.copytree(stock, root/stock.name)
    manifests, names = [], []
    for stock in sorted(root.iterdir()):
        kml = stock/(stock.name+'.kml')
        if not kml.is_file():
            continue
        text, _, _, buttons, switches = layouts.read_layout(kml)
        width, height = layouts.source_canvas(text, stock)
        orientation = 'portrait' if width > height else 'landscape'
        manifest = layouts.generate(stock, orientation)
        variant = root/(stock.name+'-'+orientation)
        generated, offset, size, keys, controls = layouts.read_layout(variant/kml.name)
        canvas = layouts.source_canvas(generated, variant)
        assert canvas == tuple(manifest['canvas'])
        assert (canvas[0] > canvas[1]) == (orientation == 'landscape')
        assert (variant/(stock.name+'.ncd')).read_bytes() == (stock/(stock.name+'.ncd')).read_bytes()
        # Keys preserve physical codes and the original banks' relative spacing.
        original = {int(b['head'].split()[1]): b for b in buttons}
        current = {int(b['head'].split()[1]): b for b in keys}
        assert original.keys() == current.keys()
        if stock.name in ('41c', '41cv', '41cx'):
            assert size == (508, 96)
            banks = layouts.keyboard_banks(text, buttons, stock, orientation)
            bottoms = []
            for bank in banks:
                relocated = [current[int(b['head'].split()[1])] for b in bank['keys']]
                bottoms.append(max(b['old'][1]+layouts.key_size(b, variant)[1] for b in relocated))
                translations = {(current[int(b['head'].split()[1])]['old'][0]-2*b['old'][0],
                                 current[int(b['head'].split()[1])]['old'][1]-2*b['old'][1]) for b in bank['keys']}
                assert len(translations) == 1
            assert bottoms[0] == bottoms[1]
            numeric = [current[int(b['head'].split()[1])] for b in banks[1]['keys']]
            assert offset[1]+size[1] < min(b['old'][1] for b in numeric)
            assert offset[0]+size[0] <= canvas[0]
        if 'card_band' in manifest:
            x, y, w, h = manifest['card_band']
            # Two text rows with four canvas pixels of inset on each edge
            # fit even the smallest 97 band (25px content height per row).
            assert h//2-8 >= 25
            assert x >= 0 and y >= 0 and x+w <= canvas[0] and y+h <= canvas[1]
            function = [current[i] for i in range(11, 16)]
            stock_function = [original[i] for i in range(11, 16)]
            _, band_y, _, band_h = layouts.card_band(stock.name, [
                (b['old'][0], b['old'][1], *layouts.key_size(b, stock)) for b in stock_function])
            gap = min(b['old'][1] for b in stock_function) - band_y - band_h   # 4 on the stock 65/67/97
            assert y+h+2*gap == min(b['old'][1] for b in function)
            assert manifest['card_function_centers'] == [b['old'][0]+layouts.key_size(b, variant)[0]//2 for b in function]
            # Native switch sizes are image-derived; measure the actual source art.
            import re
            from PIL import Image
            blocks = re.findall(r'(?ms)^switch\s+\d+\s*\n(.*?)^end', text)
            for block, control in zip(blocks, controls):
                images = re.findall(r'image\s+"([^"]+)"', block)
                heights = []
                for name in images:
                    with Image.open(stock/name) as image:
                        heights.append(image.height)
                switch_height = max(heights)*2
                assert control['old'][1]+switch_height <= y, (stock.name, 'switch overlaps card band')
        manifests.append(manifest)
        names.append(stock.name)
    assert names == MODELS, sorted(set(names) ^ set(MODELS))
    (root/'layouts.json').write_text(json.dumps(manifests, indent=2)+'\n')
    print(f'PASS: {len(manifests)} generated layouts; HP41 aligned banks/enlarged LCD; source-aligned card bands')


def main():
    prepared = Path(sys.argv[1])
    if len(sys.argv) > 2:
        root = Path(sys.argv[2])
        root.mkdir(parents=True)
        check(prepared, root)
    else:
        with tempfile.TemporaryDirectory(prefix='np-geometry-') as directory:
            check(prepared, Path(directory))


if __name__ == '__main__':
    main()
