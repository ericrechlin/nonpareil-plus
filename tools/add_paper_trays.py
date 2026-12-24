#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Reproduce the added rear paper tray for the stock HP-19C skin.

The HP-10 skin has its own printer window since 0.14.

Original faceplate pixels and every control move down by exactly 96 pixels.
The old artwork has no paper region: the new tray is an intentional schematic
extension, not a claim to reproduce an original photograph. Source licenses
and image credits remain in the KML. Running this script again is idempotent.
"""
from pathlib import Path
import re
from PIL import Image, ImageDraw
ROOT = Path(__file__).resolve().parents[1]
MARKER = '# Embedded paper tray: schematic rear extension of 96 pixels.'


def shift(text, delta):
    for pattern in (r'(^display\s*\n\s*offset\s+)(\d+)\s+(\d+)',
                    r'(^switch\s+\d+\s*\n\s*offset\s+)(\d+)\s+(\d+)',
                    r'(^button\s+[^\n]*?\boffset\s+)(\d+)\s+(\d+)'):
        text = re.sub(pattern, lambda m: f'{m[1]}{m[2]} {int(m[3])+delta}', text, flags=re.M)
    return text


def extend(model, relative, background, overlay=None):
    folder = ROOT / relative
    path = folder / (model + '.kml')
    text = path.read_text()
    if MARKER in text:
        text = shift(text, -96).replace(MARKER+'\n', '')
        text = re.sub(r'^paper offset \d+ \d+ size \d+ \d+ end\n', '', text, flags=re.M)
    def source(name):
        for parent in (folder, *folder.parents):
            p = parent / name
            if p.is_file(): return p
            if parent == ROOT / 'nui': break
        raise FileNotFoundError(name)
    for name, new_name, transparent in ((background, model+'-paper-background.png', False),
                                        (overlay, model+'-paper-overlay.png', True)):
        if name is None: continue
        with Image.open(source(name)) as original:
            original = original.convert('RGBA')
            width, height = original.size
            image = Image.new('RGBA', (width,height+96), (0,0,0,0) if transparent else (48,48,48,255))
            image.paste(original, (0,96))
            if not transparent:
                draw = ImageDraw.Draw(image)
                draw.rectangle((7,7,width-8,88), fill=(16,16,16,255))
                draw.rectangle((8,8,width-9,87), fill=(255,255,248,255))
            image.save(folder/new_name)
        # Handles both an original and previously transformed KML.
        text = text.replace('"'+name+'"', '"'+new_name+'"')
    with Image.open(source(background)) as original: width=original.width
    text = shift(text, 96)
    text = MARKER+'\n'+text.rstrip()+f'\n\npaper offset 8 8 size {width-16} 80 end\n'
    if not re.search(r'\borientation\s+"',text):
        text=re.sub(r'(^global\s*\n)',r'\1\torientation "vertical"\n',text,count=1,flags=re.M)
    path.write_text(text)


if __name__ == '__main__':
    extend('19c', 'nui/sting/19c', 'sting-background.png', '19c-overlay.png')
