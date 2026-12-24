#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Render an HP-41 keyboard overlay on the 41's face, beside the image it was traced from.

    python3 tools/overlay_render.py OVERLAY.nov [--photo IMAGE] [--model 41cx] [--landscape] [--scale 2] -o OUT.png

Uses build/native-small/np-overlay-dump (tests/overlay_dump.c), which applies the
overlay exactly as the app does. With --photo the picture goes to the right,
scaled to the face's height (a transparent photograph on mid grey). OVERLAY '-'
renders the plain face.
"""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
DUMP = ROOT / 'build/native-small/np-overlay-dump'
FACES = ROOT / 'pacs/adaptive/faces'


def render(overlay, model='41cx', landscape=False, scale=2.0, blank=False):
    stem = model + ('-blanknut' if blank else '') + ('-landscape' if landscape else '')
    face = FACES / f'{stem.split("-")[0]}-adaptive' / f'{stem}.face'
    if not face.is_file():   # the 41CV and 41CX differ from the 41C only in the nameplate
        face = FACES / '41c-adaptive' / f'41c{stem[len(model):]}.face'
    size = (558, 350) if landscape else (327, 619)
    w, h = round(size[0] * scale), round(size[1] * scale)
    with tempfile.NamedTemporaryFile(suffix='.bgra') as tmp:
        subprocess.run([str(DUMP), str(face), str(overlay), str(w), str(h), tmp.name], check=True)
        return Image.frombuffer('RGBA', (w, h), Path(tmp.name).read_bytes(), 'raw', 'BGRA', 0, 1).convert('RGB')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('overlay')
    ap.add_argument('--photo')
    ap.add_argument('--model', default='41cx')
    ap.add_argument('--landscape', action='store_true')
    ap.add_argument('--blank', action='store_true')
    ap.add_argument('--scale', type=float, default=2.0)
    ap.add_argument('-o', '--output', required=True)
    a = ap.parse_args()
    img = render(a.overlay, a.model, a.landscape, a.scale, a.blank)
    if a.photo:
        photo = Image.open(a.photo).convert('RGBA')
        bg = Image.new('RGBA', photo.size, (110, 110, 110, 255))
        bg.alpha_composite(photo)
        # crop the empty top of the photograph (transparent rows)
        box = photo.getchannel('A').getbbox()
        if box:
            bg = bg.crop((0, max(box[1] - 6, 0), photo.width, photo.height))
        s = img.height / bg.height
        bg = bg.convert('RGB').resize((round(bg.width * s), img.height), Image.LANCZOS)
        out = Image.new('RGB', (img.width + 10 + bg.width, img.height), (255, 255, 255))
        out.paste(img, (0, 0))
        out.paste(bg, (img.width + 10, 0))
        img = out
    img.save(a.output)
    print('wrote', a.output)


if __name__ == '__main__':
    main()
