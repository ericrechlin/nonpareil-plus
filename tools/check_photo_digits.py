#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check that a packaged Photo skin draws the Default face's digits: their outlines, and their
spacing relative to their height."""
import argparse
import csv
import io
import math
from pathlib import Path
import re
import sys
import zipfile

from PIL import Image, ImageChops, ImageDraw

from photo_faceplate_geometry import PHOTOS
from photo_faceplates import DEFAULT_FACES, ROOT, face_display, segment_polygons


def digit_mask(archive, model):
    """The numeral 8 of the skin's segment tiles, and the tile width (the digit pitch)."""
    folder = f'faceplate-pacs/photo/{model}-photo/'
    kml = archive.read(f'{folder}{model}.kml').decode('latin1')
    w, h = map(int, re.search(r'^\s*digits \d+ size (\d+) (\d+)', kml, re.M).groups())
    with Image.open(io.BytesIO(archive.read(folder + 'segments.png'))) as image:
        alpha = image.getchannel('A')
    bits = re.findall(r"^\s*segment '([a-q])'", kml, re.M)
    numeral = Image.new('L', (w, h))
    for bit in 'abcdefg':
        i = bits.index(bit)
        numeral = ImageChops.lighter(numeral, alpha.crop((0, i*h, w, (i+1)*h)))
    return numeral, w


def dimensions(mask):
    """Measure subpixel extents at half coverage along the two projections."""
    def span(projection):
        samples = [0, *projection, 0]
        start = next(i for i, value in enumerate(samples) if value >= 128)
        stop = len(samples)-1-next(i for i, value in enumerate(reversed(samples)) if value >= 128)
        left = start-1 + (127.5-samples[start-1])/(samples[start]-samples[start-1])
        right = stop + (samples[stop]-127.5)/(samples[stop]-samples[stop+1])
        return right-left

    return (span([mask.crop((x, 0, x+1, mask.height)).getextrema()[1] for x in range(mask.width)]),
            span([mask.crop((0, y, mask.width, y+1)).getextrema()[1] for y in range(mask.height)]))


def aspect(polygons):
    x, y = zip(*(point for bit in 'abcdefg' for point in polygons[bit][0]))
    return (max(y)-min(y))/(max(x)-min(x))


def normalized(mask):
    core = mask.point(lambda value: 255 if value >= 128 else 0)
    return mask.crop(core.getbbox()).resize((64, 96), Image.Resampling.BILINEAR)


def outline_mask(polygons):
    """The numeral's seven segments drawn at 16 times the normalized size, then normalized."""
    xs, ys = zip(*(point for bit in 'abcdefg' for ring in polygons[bit] for point in ring))
    k = 16 * 96 / (max(ys) - min(ys))
    image = Image.new('L', (round((max(xs) - min(xs)) * k) + 2, 16 * 96 + 2))
    draw = ImageDraw.Draw(image)
    for bit in 'abcdefg':
        for n, ring in enumerate(polygons[bit]):
            draw.polygon([((x - min(xs)) * k + 1, (y - min(ys)) * k + 1) for x, y in ring], fill=0 if n else 255)
    return normalized(image)


def drawn_mask(polygons, height):
    """The numeral's seven segments drawn as the Photo builder draws them: at the photo's own pixel
    size (the numeral HEIGHT pixels tall), 16 times supersampled and box-filtered, then normalized.
    Thin outlines (the HP-01's) are compared at the resolution they are shown at."""
    xs, ys = zip(*(point for bit in 'abcdefg' for ring in polygons[bit] for point in ring))
    scale = height / (max(ys) - min(ys))
    w, h = math.ceil((max(xs) - min(xs)) * scale) + 2, math.ceil(height) + 2
    image = Image.new('L', (w * 16, h * 16))
    draw = ImageDraw.Draw(image)
    for bit in 'abcdefg':
        for n, ring in enumerate(polygons[bit]):
            draw.polygon([((x - min(xs)) * scale * 16 + 16, (y - min(ys)) * scale * 16 + 16) for x, y in ring],
                         fill=0 if n else 255)
    return normalized(image.resize((w, h), Image.Resampling.BOX))


def overlap(first, second):
    def coverage(image):
        return sum(alpha * count for alpha, count in enumerate(image.histogram()))

    return coverage(ImageChops.darker(first, second)) / coverage(ImageChops.lighter(first, second))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('photo', type=Path)
    parser.add_argument('--default-faces', type=Path, default=DEFAULT_FACES,
                        help='the Default faces, one folder per model (default: pacs/adaptive/faces)')
    args = parser.parse_args()
    check(args, parser, args.default_faces)


def check(args, parser, defaults):
    evidence = csv.writer(sys.stdout)
    evidence.writerow(('Model', 'Series', 'Default height / width', 'Photo height / width',
                       'Aspect residual (px)', 'Shape overlap with Default', 'Overlap as drawn',
                       'Default pitch / height',
                       'Photo pitch / height', 'Pitch residual (px)', 'Result'))
    failures = []
    with zipfile.ZipFile(args.photo) as archive:
        for model in sorted(PHOTOS):
            stock, = (ROOT / 'nui').glob(f'**/{model}.kml')
            family = stock.relative_to(ROOT / 'nui').parts[0]
            face = (defaults / f'{model}-adaptive' / f'{model}.face').read_text()
            outlines = segment_polygons(face)
            ref = aspect(outlines)
            _, _, (_, _, cell_w, _) = face_display(face)
            ys = [y for bit in 'abcdefg' for ring in outlines[bit] for _, y in ring]
            ref_pitch = cell_w / (max(ys) - min(ys))
            mask, pitch = digit_mask(archive, model)
            w, h = dimensions(mask)
            sharp = overlap(normalized(mask), outline_mask(outlines))
            # The same outline drawn at the photo's pixel size: an antialiased mask a few pixels
            # thick cannot match a sharp outline, and should not have to.
            similarity = max(sharp, overlap(normalized(mask), drawn_mask(outlines, h)))
            # A one-pixel sampling allowance on either dimension covers the
            # smallest native masks; the pitch is rounded to whole pixels.
            error = abs(h-ref*w)
            pitch_error = abs(pitch-ref_pitch*h)
            passed = error <= max(1.25, 0.85*ref) and similarity >= 0.66 and pitch_error <= 0.5 + ref_pitch
            evidence.writerow((model, family, f'{ref:.3f}', f'{h/w:.3f}', f'{error:.2f}', f'{sharp:.3f}', f'{similarity:.3f}',
                               f'{ref_pitch:.3f}', f'{pitch/h:.3f}', f'{pitch_error:.2f}',
                               'PASS' if passed else 'FAIL'))
            if not passed:
                failures.append(model)
    if failures:
        parser.exit(1, 'Digit shape check failed for ' + ', '.join(failures) + '\n')


if __name__ == '__main__':
    main()
