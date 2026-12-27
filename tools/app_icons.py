#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the Windows, Linux, web and Android application icons. Design by Warren Young.

Run python3 tools/app_icons.py from a checkout with Pillow and NumPy.
The transparent masters live in tools/artwork. The small drawings put
the slash in front of the equals sign and align the bars to whole pixels.
"""
import argparse
from io import BytesIO
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
RES = 'android/app/src/main/res'
HICOLOR = (16, 22, 24, 32, 36, 48, 64, 72, 96, 128, 192, 256, 512)
WINDOWS = (16, 24, 32, 48, 64, 256)
DENSITIES = dict(mdpi=108, hdpi=162, xhdpi=216, xxhdpi=324, xxxhdpi=432)
BACKGROUND = '#EDF2F8'

# The two small hicolor sizes between the masters need their own pixel grids.
# Ring width, slash width, key half-width, bar ends and vertical bounds.
INTERMEDIATE = {
    22: (1.8, 1.9, 8.2, (6, 16, (7, 10), (12, 15))),
    36: (3.0, 3.0, 12.6, (11, 25, (12, 16), (20, 24))),
}


def small_icon(size):
    """Keep the bars on whole pixels. Supersample the bevels and curves."""
    ring, slash, half, bars = INTERMEDIATE[size]
    k = 16
    n = size * k
    center = n / 2
    outer = center - .25 * k
    inner = outer - ring * k
    y, x = np.mgrid[:n, :n] + .5 - center
    radius = np.hypot(x, y)
    key = Image.new('RGBA', (n, n))
    h = half * k
    ImageDraw.Draw(key).rounded_rectangle((center-h, center-h, center+h, center+h),
                                          .2*h, fill=(8, 14, 20))

    def bevel(inset, bottom, light, dark):
        mask = Image.new('L', key.size)
        ImageDraw.Draw(mask).rounded_rectangle((center-h+inset, center-h+inset,
                                                center+h-inset, center+h-bottom), .18*h, fill=255)
        rgb = np.repeat(np.linspace(light, dark, n)[:, None, :], n, axis=1)
        key.paste(Image.fromarray(rgb.astype('uint8')).convert('RGBA'), (0, 0), mask)

    bevel(.55*k, .55*k, (98, 170, 214), (24, 84, 122))
    bevel(.17*h, .17*h*1.7, (52, 146, 198), (40, 124, 176))
    key.putalpha(Image.fromarray(np.where(radius < inner + .3*k, np.asarray(key.getchannel('A')), 0)))

    # One continuous ring and slash with a fine highlight on the upper left.
    distance = np.abs(x + y) / np.sqrt(2)
    w = slash * k / 2
    mask = ((radius <= outer) & (radius >= inner)) | ((distance <= w) & (radius < inner + 1))
    pixels = np.zeros((n, n, 4), 'uint8')
    pixels[..., 3] = mask * 255
    edge = .45 * k
    up = -(.45*x + .9*y) / np.maximum(radius, 1)
    shade = np.where((radius > outer-edge) & (radius <= outer), up, 0)
    shade += np.where((radius >= inner) & (radius < inner+edge) & (distance > w), -up, 0)
    shade += np.where((distance <= w) & (distance > w-edge) & (radius < inner),
                      np.where(x+y < 0, .8, -.6), 0)
    for i, (base, light, dark) in enumerate(((46, 158, 20), (56, 166, 26), (78, 184, 40))):
        value = base + (light-base)*np.clip(shade, 0, 1)*.8 + (base-dark)*np.clip(shade, -1, 0)*.7
        pixels[..., i] = np.where(mask, value, 0)

    x0, x1, *rows = bars
    for y0, y1 in rows:
        ImageDraw.Draw(key).rectangle((x0*k, y0*k, x1*k-1, y1*k-1), fill=(250, 251, 253))
    key.alpha_composite(Image.fromarray(pixels))
    return key.convert('RGBa').resize((size, size), Image.Resampling.BOX).convert('RGBA')


def scaled(master, size):
    # Filter premultiplied colors so the matte cannot bleed through transparent pixels.
    icon = master.convert('RGBa').resize((size, size), Image.Resampling.LANCZOS,
                                        reducing_gap=3).convert('RGBA')
    if size <= 48:
        sharpened = icon.convert('RGB').filter(ImageFilter.UnsharpMask(.6, 70, 0))
        sharpened.putalpha(icon.getchannel('A'))
        return sharpened
    return icon


def png(image):
    out = BytesIO()
    image.save(out, 'PNG', compress_level=9)
    return out.getvalue()


def ico(images):
    """32-bit Windows DIBs with an AND mask, plus a PNG at 256 pixels."""
    directory = bytearray(struct.pack('<3H', 0, 1, len(WINDOWS)))
    data = bytearray()
    offset = 6 + 16 * len(WINDOWS)
    for size in WINDOWS:
        image = images[size]
        if size == 256:
            entry = png(image)
        else:
            rows = image.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
            alpha = np.asarray(rows.getchannel('A'))
            mask = np.packbits(alpha == 0, axis=1)
            mask = np.pad(mask, ((0, 0), (0, -mask.shape[1] % 4)))
            header = struct.pack('<IiiHH6I', 40, size, size*2, 1, 32, 0, size*size*4, 0, 0, 0, 0)
            entry = header + rows.tobytes('raw', 'BGRA') + mask.tobytes()
        directory += struct.pack('<4BHHII', size % 256, size % 256, 0, 0, 1, 32, len(entry), offset + len(data))
        data += entry
    return bytes(directory + data)


def monochrome(size):
    """A single-color ring, slash and equals sign with negative space between strokes."""
    n = size * 4
    y, x = (np.mgrid[:n, :n] + .5) * (108 / n) - 54
    radius = np.hypot(x, y)
    distance = np.abs(x+y) / np.sqrt(2)
    ring = (radius <= 32) & (radius >= 26)
    slash = (radius <= 28) & (distance <= 3)
    bars = (np.abs(x) < 15) & (np.abs(y) >= 3) & (np.abs(y) < 9) & (distance >= 5)
    mask = Image.fromarray(((ring | slash | bars) * 255).astype('uint8'))
    image = Image.new('RGBA', (size, size), 'white')
    image.putalpha(mask.resize(image.size, Image.Resampling.BOX))
    return image


def assets():
    artwork = ROOT / 'tools/artwork'
    master = Image.open(artwork / 'equals-key.png').convert('RGBA')
    images = {}
    for s in HICOLOR:
        if s in (16, 24, 32):
            images[s] = Image.open(artwork / f'equals-key-{s}.png').convert('RGBA')
        elif s in INTERMEDIATE:
            images[s] = small_icon(s)
        else:
            images[s] = scaled(master, s)
    yield 'native/app.ico', ico(images)
    for size, image in images.items():
        yield f'native/icons/{size}.png', png(image)
    # Keep the design inside the launchers' safe circle, on an opaque tile.
    for name, size, width in (("icon-maskable", 512, 400), ("apple-touch-icon", 180, 148)):
        tile = Image.new("RGBA", (size, size), BACKGROUND)
        tile.alpha_composite(scaled(master, width), ((size-width)//2,)*2)
        yield f"web/{name}.png", png(tile.convert("RGB"))
    for density, size in DENSITIES.items():
        # The central 66 dp of a 108 dp layer survives any launcher mask.
        width = 64 * size // 108
        layer = Image.new('RGBA', (size, size))
        layer.paste(scaled(master, width), ((size-width)//2,)*2)
        # Drop any faint Lanczos fringe beyond the launcher's safe circle.
        y, x = np.ogrid[:size, :size]
        outside = (x+.5-size/2)**2 + (y+.5-size/2)**2 > (33*size/108)**2
        layer.paste((0, 0, 0, 0), (0, 0, size, size), Image.fromarray(outside))
        yield f'{RES}/mipmap-{density}/ic_launcher_foreground.png', png(layer)
        yield f'{RES}/mipmap-{density}/ic_launcher_monochrome.png', png(monochrome(size))
    header = '<?xml version="1.0" encoding="utf-8"?>\n'
    yield f'{RES}/values/ic_launcher_background.xml', (header + f'''<resources>
 <color name="ic_launcher_background">{BACKGROUND}</color>
</resources>
''').encode()
    for api in (26, 33):
        body = header + '''<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
 <background android:drawable="@color/ic_launcher_background"/>
 <foreground android:drawable="@mipmap/ic_launcher_foreground"/>
'''
        if api == 33:
            body += ' <monochrome android:drawable="@mipmap/ic_launcher_monochrome"/>\n'
        for suffix in ('', '_round'):
            yield f'{RES}/mipmap-anydpi-v{api}/ic_launcher{suffix}.xml', (body + '</adaptive-icon>\n').encode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='compare without writing')
    args = parser.parse_args()
    stale = []
    for name, data in assets():
        path = ROOT / name
        if path.is_file() and path.read_bytes() == data:
            continue
        if args.check:
            stale.append(name)
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    if stale:
        raise SystemExit('Regenerate application icons: ' + ', '.join(stale))
    print('Application icons are up to date')


if __name__ == '__main__':
    main()
