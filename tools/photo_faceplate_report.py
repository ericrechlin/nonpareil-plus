#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Make and verify a contact sheet from the native Photo faceplate captures."""
import argparse
import csv
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont, ImageStat

from photo_faceplate_geometry import PHOTOS

SCALE = 420
INSET_WIDTH = 356
DISPLAY_CROPS = ('21', '25', '29c', '38e', '55', '67', '97')
PAPER = '#181c20'
TILE = '#272d33'
TEXT = '#eef1f4'
SUBTITLE = '#b9c3cd'
LANCZOS = Image.Resampling.LANCZOS


def read_capture(path):
    lit = Image.open(path).convert('RGBA')
    unlit = Image.open(f'{path}.blank.png').convert('RGBA')
    x, y = map(int, Path(f'{path}.display').read_text().split())
    box = (x, y, x+unlit.width, y+unlit.height)
    blank = lit.copy()
    blank.paste(unlit, (x, y))
    return lit, blank, box


def fit_thumb(image):
    # A single maximum edge gives the two faces in each pair the same scale.
    factor = SCALE / max(image.size)
    return image.resize(tuple(round(n*factor) for n in image.size), LANCZOS)


def composite(image):
    frame = Image.new('RGBA', image.size, TILE)
    frame.alpha_composite(image)
    return frame.convert('RGB')


def ink(lit, blank):
    red, green, blue = ImageChops.difference(lit.convert('RGB'), blank.convert('RGB')).split()
    delta = ImageChops.lighter(ImageChops.lighter(red, green), blue)
    hist = delta.histogram()
    visible = sum(hist[24:])
    if not visible:
        raise ValueError('No visible live display ink')
    peak = max(i for i, count in enumerate(hist) if count)
    core = delta.point([255 if i >= peak*0.9 else 0 for i in range(256)])
    rgb = tuple(round(v) for v in ImageStat.Stat(lit.convert('RGB'), core).mean)
    # The 90th percentile has to represent multiple pixels and is measured
    # above the same visibility threshold on Photo and the reference skin.
    rank = max(1, (visible+9)//10)
    for contrast in range(255, 23, -1):
        rank -= hist[contrast]
        if rank <= 0:
            return rgb, contrast, visible


def panel(sheet, capture, x, y, label, draw, font):
    lit, blank, box = capture
    draw.text((x+SCALE//2, y+9), label, fill=SUBTITLE, font=font, anchor='mt')
    thumb = composite(fit_thumb(lit))
    tx = x+(SCALE-thumb.width)//2
    ty = y+29+(SCALE-thumb.height)//2
    sheet.paste(thumb, (tx, ty))
    # Measure the pixels as placed on the final sheet, including its
    # resampling and the background beneath the transparent case.
    shown = sheet.crop((tx, ty, tx+thumb.width, ty+thumb.height))
    metrics = ink(shown, composite(fit_thumb(blank)))
    crop = lit.crop(box)
    factor = min(INSET_WIDTH/crop.width, 94/crop.height)
    inset = crop.resize(tuple(round(edge*factor) for edge in crop.size), LANCZOS)
    sheet.paste(composite(inset), (x+(SCALE-inset.width)//2, y+SCALE+35+(94-inset.height)//2))
    return metrics, crop


def rgb_text(rgb):
    return '#{:02x}{:02x}{:02x}'.format(*rgb)


def luma(rgb):
    return round(sum(value*weight for value, weight in zip(rgb, (0.2126, 0.7152, 0.0722))), 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('captures', type=Path, help='renders from test_photo_faceplates.py')
    parser.add_argument('sheet', type=Path)
    parser.add_argument('metrics', type=Path)
    parser.add_argument('crops', type=Path)
    parser.add_argument('--adaptive', action='store_true', help='show bundled Adaptive for every model')
    args = parser.parse_args()
    args.crops.mkdir(parents=True, exist_ok=True)
    tile_w, tile_h, gap, header = 2*SCALE+20, SCALE+160, 12, 78
    sheet = Image.new('RGB', (4*tile_w+5*gap, 9*tile_h+10*gap+header), PAPER)
    draw = ImageDraw.Draw(sheet)
    title = ImageFont.load_default(size=32)
    model_font = ImageFont.load_default(size=23)
    label_font = ImageFont.load_default(size=16)
    heading = 'Nonpareil+ Photo and Adaptive faceplates' if args.adaptive else 'Nonpareil+ faceplates'
    draw.text((gap*2, 10), heading, fill=TEXT, font=title)
    draw.text((gap*2, 50), 'Live displays at matched face scale, with enlarged display windows',
              fill=SUBTITLE, font=label_font)

    failures = []
    with args.metrics.open('w', newline='', encoding='utf-8') as output:
        report = csv.writer(output)
        report.writerow(('Model', 'Display', 'Reference', 'Reference native ink RGB', 'Photo native ink RGB',
                         'Reference sheet ink RGB', 'Photo sheet ink RGB', 'Reference sheet ink luma',
                         'Photo sheet ink luma', 'Reference sheet contrast',
                         'Photo sheet contrast', 'Photo / reference contrast (%)',
                         'Reference visible pixels', 'Photo visible pixels'))
        for n, (model, fit) in enumerate(sorted(PHOTOS.items())):
            title = f'HP-{model.upper()}'
            x = gap+(n%4)*(tile_w+gap)
            y = header+gap+(n//4)*(tile_h+gap)
            draw.rounded_rectangle((x, y, x+tile_w-1, y+tile_h-1), radius=10, fill=TILE)
            draw.text((x+12, y+7), title, fill=TEXT, font=model_font)
            classic = args.captures / f'{model}-classic.png'
            variant = 'classic' if not args.adaptive and classic.is_file() else 'adaptive'
            reference = 'Classic Nonpareil' if variant == 'classic' else 'Bundled Adaptive'
            measurements = []
            for column, (kind, label) in enumerate(((variant, reference), ('photo', 'Photo'))):
                capture = read_capture(args.captures / f'{model}-{kind}.png')
                thumb, crop = panel(sheet, capture, x+10+column*SCALE, y+35, label, draw, label_font)
                native_rgb, _, _ = ink(crop, capture[1].crop(capture[2]))
                measurements.append((native_rgb, *thumb))
                if model in DISPLAY_CROPS:
                    crop.save(args.crops / f'HP-{model.upper()}-{kind}.png')
            (ref_native, ref_rgb, ref_signal, ref_pixels), (native, rgb, signal, pixels) = measurements
            ratio = 100*signal/ref_signal
            report.writerow((title, 'LCD' if fit.lcd else 'LED', reference, rgb_text(ref_native), rgb_text(native),
                             rgb_text(ref_rgb), rgb_text(rgb), luma(ref_rgb), luma(rgb), ref_signal, signal,
                             round(ratio, 1), ref_pixels, pixels))
            if not args.adaptive and (ratio < 75 or pixels < 20 or
                                      max(abs(a-b) for a, b in zip(native, ref_native)) > 16):
                failures.append(title)
    sheet.save(args.sheet)
    if failures:
        parser.exit(1, 'Display comparison failed for ' + ', '.join(failures) + '\n')


if __name__ == '__main__':
    main()
