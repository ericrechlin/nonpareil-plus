#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compose prototype PPM output; Pillow is a development-only dependency."""
from pathlib import Path
import argparse
from PIL import Image, ImageDraw, ImageFont
p=argparse.ArgumentParser();p.add_argument('directory',type=Path);args=p.parse_args()
font=ImageFont.truetype('DejaVuSans.ttf',14)
small=ImageFont.truetype('DejaVuSans.ttf',12)
for model in ('15c','35','41cv'):
    patterns=('firmware','all-on','alternating','neighbors','off')
    sample=Image.open(args.directory/f'{model}-firmware-point.ppm')
    w,h=sample.size
    cellw=max(330,w*2+12);rowh=h*2+48
    image=Image.new('RGB',(cellw*3,50+rowh*len(patterns)), '#eeeeee')
    draw=ImageDraw.Draw(image)
    headers=('Current native, enlarged 2× nearest','Coverage native, enlarged 2× nearest','Coverage built directly at 2× (future)')
    for col,title in enumerate(headers):draw.text((col*cellw+8,10),title,fill='black',font=small)
    for row,pattern in enumerate(patterns):
        y=50+row*rowh
        for col,kind in enumerate(('point','coverage','direct2x')):
            src=Image.open(args.directory/f'{model}-{pattern}-{kind}.ppm')
            if col!=2:src=src.resize((w*2,h*2),Image.Resampling.NEAREST)
            draw.text((col*cellw+8,y),f'{model}: {pattern}',fill='black',font=font)
            image.paste(src,(col*cellw+8,y+25))
    image.save(args.directory/f'{model}-comparison.png')
    # A native-size pair prevents enlarged previews from masking legibility.
    native=Image.new('RGB',(max(w+12,340),2*(h+30)),'#eeeeee');draw=ImageDraw.Draw(native)
    for i,kind in enumerate(('point','coverage')):
        draw.text((6,i*(h+30)),kind,fill='black',font=font)
        native.paste(Image.open(args.directory/f'{model}-firmware-{kind}.ppm'),(6,i*(h+30)+22))
    native.save(args.directory/f'{model}-native.png')
