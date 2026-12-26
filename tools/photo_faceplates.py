#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the Photo faceplate pac from the verified photographs in upstream/photos."""
import argparse
from collections import Counter
import hashlib
import io
import json
import math
from pathlib import Path
import re
import shutil
import tempfile
import xml.etree.ElementTree as ET

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageOps

import face_fonts
import voyager_lcd
from faceplate_pac import model_title, package
import hp75_face_geometry as HP75
from photo_faceplate_geometry import CARD_INSETS, PHOTOS, SWITCH_LEGENDS

ROOT = Path(__file__).resolve().parents[1]
REVISION = '92424bf1f08406594a7e15102dfc2a55c336e280'
# Photographs taken from a later Real Calcs commit.
REVISIONS = {
    HP75.PHOTO: HP75.PHOTO_REVISION,
}
# Faces laid out from their own measurements rather than fitted to a stock KML: model -> photo.
MEASURED = {'75c': HP75.PHOTO}
# The Default faces, one folder per model: <model>-adaptive/<model>.face with its fonts. The Photo faces
# take their displays, switches and the HP-95C's keys from these.
DEFAULT_FACES = ROOT / 'pacs/adaptive/faces'
BLOBS = ROOT / 'tools/data/photo-faceplates-blobs.json'
PHOTO_BASELINE = ROOT / 'tools/data/photo-0.8.sha256'
CORRECTED_PHOTOS = {
    'HP 01.png': 'aa412ed2ff12c7dce04dd30d9ea6e680c8d2b57b1435aef0ea9a95060bd8e334',
    'HP 37E.png': 'b98eb54aa250e7800386d1572320502d8735bde56fe3a8c88b5a3575bcfc696c',
}
# The photographs. Those not corrected here are Real Calcs files, checked against BLOBS.
STORED = ROOT / 'upstream/photos'
# Eric Rechlin's corrected HP-95C face: the finished face at the pac's size, cut
# from its background and registered to the measured frame, with his color corrections. It is
# used as it is. photo: (file in STORED, SHA-256, size)
CORRECTED_FACES = {
    'HP 95C.png': ('HP 95C.png', '50cc9b36ad62d608dde5e97d744f49e171f4e9845a0925ef2d9f9fb1d88fdd08',
                   (1553, 1384)),
}
SWITCH_ART = ROOT / 'tools/data/photo-switches'
MAX_EDGE = 2048
MAX_PIXELS = 2_150_000
TITLE = 'Photo'
# The Android companion app's name, in the launcher and Settings.
APP_LABEL = 'Nonpareil+ Photo Faceplates'

KML_BUTTON = re.compile(r'^button\s+(-?\d+)\s+(?:image "([^"]+)"|size (\d+) (\d+))'
                        r'\s+offset\s+(\d+)\s+(\d+)', re.M)


def corrected_face(name):
    file, digest, size = CORRECTED_FACES[name]
    data = (STORED / file).read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f'{file} differs from Eric Rechlin’s corrected face')
    with Image.open(io.BytesIO(data), formats=['PNG']) as image:
        image.verify()
    with Image.open(io.BytesIO(data)) as original:
        photo = original.convert('RGBA')
    if photo.size != size:
        raise ValueError(f'{file}: {photo.size}, expected {size}')
    photo.info.clear()
    return photo


def cut_background(photo, clear):
    """Make the photograph's flat background (the transparent color) transparent where it
    reaches the border, leaving the same color inside the calculator alone."""
    rgb = photo.convert('RGB')
    key = Image.new('RGB', rgb.size, clear)
    flat = ImageChops.difference(rgb, key).convert('L').point(lambda v: 255 if v <= 2 else 0)
    region = ImageOps.expand(flat, 1, 255)
    ImageDraw.floodfill(region, (0, 0), 128)
    inside = region.crop((1, 1, rgb.width + 1, rgb.height + 1)).point(lambda v: 0 if v == 128 else 255)
    rgb.putalpha(inside)
    return rgb


def photo_image(name, sources, blob, inputs=None):
    revision = REVISIONS.get(name, REVISION)
    if name in CORRECTED_FACES:
        return corrected_face(name)
    if name in CORRECTED_PHOTOS:
        data = (STORED / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != CORRECTED_PHOTOS[name]:
            raise ValueError(f'{name} differs from Eric Rechlin’s corrected attachment')
    else:
        data = ((sources or STORED) / name).read_bytes()
    if name not in CORRECTED_PHOTOS and hashlib.sha1(f'blob {len(data)}\0'.encode() + data).hexdigest() != blob:
        raise ValueError(f'{name} differs from Real Calcs at {revision}')
    with Image.open(io.BytesIO(data), formats=['PNG']) as image:
        image.verify()
    if inputs is not None and name not in CORRECTED_PHOTOS:
        inputs.mkdir(parents=True, exist_ok=True)
        (inputs / name).write_bytes(data)
    with Image.open(io.BytesIO(data)) as original:
        photo = original.convert('RGBA')
    if name == HP75.PHOTO:
        photo = cut_background(photo, HP75.CLEAR)
    # Native skin preflight counts the decoded PNG, its converted pixels,
    # backing frame and asset bookkeeping. Wide Topcats reach that budget
    # before a portrait photo at the same long-edge limit.
    factor = min(1, MAX_EDGE/max(photo.size), math.sqrt(MAX_PIXELS/(photo.width*photo.height)))
    if factor < 1:
        size = tuple(math.floor(edge*factor) for edge in photo.size)
        # Positive weights and premultiplied color keep transparent neighbors
        # from introducing bright or dark ringing at the photographed edge.
        photo = photo.convert('RGBa').resize(size, Image.Resampling.BOX).convert('RGBA')
    photo.info.clear()
    return photo


def resolve_asset(layout, name):
    for directory in layout.parents:
        asset = directory / name
        if asset.is_file():
            return asset
        if directory.name == 'nui':
            break
    raise FileNotFoundError(f'{name} for {layout}')


def key_banks(model, layout, kml, face):
    banks = [[], []] if model in ('91', '92', '95c', '97') else [[]]
    if model == '95c':
        # The Default face's keyboard (it has no stock skin): the two banks either side of the
        # widest gap between key columns. Code 255 is not a key of the keyboard.
        keys = [(int(code), *map(float, rest)) for code, *rest in
                re.findall(r'^key (-?\d+) ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+)', face, re.M) if code != '255']
        columns = sorted({x for _, x, _, _, _ in keys})
        gap = max(zip(columns, columns[1:]), key=lambda pair: pair[1] - pair[0])
        for key in keys:
            banks[int(key[1] > gap[0])].append(key)
    else:
        for code, image, w, h, x, y in KML_BUTTON.findall(kml):
            if image:
                with Image.open(resolve_asset(layout, image)) as sprite:
                    w, h = sprite.size
            code, x, y, w, h = map(int, (code, x, y, w, h))
            banks[int(len(banks) > 1 and code < 0)].append((code, x, y, w, h))
    return banks


def fit_keys(keys, bank, factor):
    # A vertical ENTER or + belongs to its upper row. Coalesce small offsets
    # in the template (e.g. the raised operator keys of the HP-35).
    rows = []
    for key in sorted(keys, key=lambda k: k[2]):
        if not rows or key[2] > rows[-1][0][2] + 4:
            rows.append([])
        rows[-1].append(key)
    for i, (row, cy, left, right) in enumerate(zip(rows, bank.rows, bank.first, bank.last, strict=True)):
        row.sort(key=lambda k: k[1])
        centers = [x+w/2 for _, x, _, w, _ in row]
        span = centers[-1]-centers[0]
        sx = (right-left)/span
        normal_height = Counter(key[4] for key in row).most_common(1)[0][0]
        fitted = [left + (x - centers[0])*sx for x in centers]
        if bank.centers and i in bank.centers:
            fitted = bank.centers[i]
            sx = (fitted[-1]-fitted[0])/span
        height = bank.row_heights.get(i, bank.height) if bank.row_heights else bank.height
        for j, (cx, (code, _, _, w, h)) in enumerate(zip(fitted, row, strict=True)):
            w *= sx * bank.width_scale
            if bank.first_width and i >= bank.first_width[0] and j == 0:
                w = bank.first_width[1]
            h *= height / normal_height
            # Tall keys start at the same height as the rest of the row.
            top = cy - height / 2
            yield code, scaled((cx-w/2, top, cx+w/2, top+h), factor)


def geometry_line(rect):
    x, y, right, bottom = rect
    return f'offset {x} {y} size {right-x} {bottom-y}'


def clean_led(photo, rect, background):
    """Remove photographed segment reflections while retaining the lens' shading."""
    x, y, right, bottom = rect
    # Average a narrow strip at each edge of the lens. Blur horizontally
    # beyond one digit pitch so reflections do not carry into the clean row.
    width = right-x
    sample = max(2, (bottom-y)//12)
    blur = ImageFilter.GaussianBlur(width/18)
    tint = Image.new('RGBA', (width, 1), (*background, 255))
    top = photo.crop((x, y, right, y+sample)).resize((width, 1), Image.Resampling.BOX).filter(blur)
    lower = photo.crop((x, bottom-sample, right, bottom)).resize((width, 1), Image.Resampling.BOX).filter(blur)
    # Retain the photograph's shading and feather into the unedited bezel.
    top = ImageChops.darker(top, Image.blend(tint, top, 0.35))
    lower = ImageChops.darker(lower, Image.blend(tint, lower, 0.35))
    feather = max(2, (bottom-y)//5)
    horizontal = Image.frombytes('L', (width, 1), bytes(
        min(255, 255*min(i, width-1-i)//feather) for i in range(width)))
    for row in range(y, bottom):
        line = Image.blend(top, lower, (row-y)/(bottom-y-1))
        edge = min(row-y, bottom-1-row, feather)
        mask = horizontal if edge == feather else horizontal.point(lambda v: v*edge/feather)
        photo.paste(line, (x, row), mask)


def segment_polygons(adaptive):
    polygons = {}
    for kind, letter, points in re.findall(r'^(segment|hole) ([a-q]) (.+)$', adaptive, re.M):
        coordinates = [float(value) for value in points.split()]
        rings = polygons.setdefault(letter, [])
        if kind == 'segment':
            rings.insert(0, list(zip(coordinates[::2], coordinates[1::2])))
        else:
            rings.append(list(zip(coordinates[::2], coordinates[1::2])))
    return polygons


def face_display(face):
    """The Default face's display: its glass (x, y, w, h), and its digit cells (count, x, y, w, h), the
    cell width being the pitch."""
    glass = tuple(map(float, re.search(r'^display\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)', face, re.M).groups()))
    count, *cells = re.search(r'^digits (.+)', face, re.M)[1].split()
    return glass, int(count), tuple(map(float, cells))


def polygon_mask(rings, width, height):
    """Area coverage from fractional vertices and 32 subscanlines per pixel."""
    samples = 32
    edges = [(a, b) for ring in rings for a, b in zip(ring, ring[1:] + ring[:1]) if a[1] != b[1]]
    mask = Image.new('L', (width, height))
    for y in range(max(0, math.floor(min(a[1] for a, _ in edges))),
                   min(height, math.ceil(max(a[1] for a, _ in edges)))):
        coverage = [0.0] * width
        for sample in range(samples):
            v = y + (sample + 0.5) / samples
            crossings = sorted(ax + (bx - ax) * (v - ay) / (by - ay)
                               for (ax, ay), (bx, by) in edges if min(ay, by) <= v < max(ay, by))
            for a, b in zip(crossings[::2], crossings[1::2]):
                for x in range(max(0, math.floor(a)), min(width, math.ceil(b))):
                    coverage[x] += min(b, x + 1) - max(a, x)
        mask.paste(Image.frombytes('L', (width, 1),
                                   bytes(round(min(1, value / samples) * 255) for value in coverage)), (0, y))
    return mask


def vector_segments(polygons, scale, pitch, cell_w, lo, hi, dest, *, fractional=False):
    """Draw the Default face's outlines at SCALE into one tile per segment, PITCH pixels wide, spanning the
    design rows LO..HI with a pixel to spare above and below. The tile's left edge is the cell's,
    shifted right where an outline passes the cell's right edge (a Topcat's decimal point), so every
    glyph keeps its whole outline. Returns the segments, the tile's height and that shift in design
    units."""
    xs = [x for rings in polygons.values() for ring in rings for x, _ in ring]
    left = min(max(0, max(xs) - cell_w), min(xs))
    top = lo - 1/scale
    height = math.ceil((hi - lo)*scale) + 2
    samples = 16
    atlas = Image.new('L', (pitch, height * len(polygons)))
    for i, rings in enumerate(polygons[bit] for bit in sorted(polygons)):
        if fractional:
            mask = polygon_mask([[((x-left)*scale, (y-top)*scale) for x, y in ring]
                                 for ring in rings], pitch, height)
        else:
            mask = Image.new('L', (pitch*samples, height*samples))
            draw = ImageDraw.Draw(mask)
            for n, ring in enumerate(rings):
                draw.polygon([(round((x-left)*scale*samples - 0.5), round((y-top)*scale*samples - 0.5))
                              for x, y in ring], fill=0 if n else 255)
            mask = mask.resize((pitch, height), Image.Resampling.BOX)
        atlas.paste(mask, (0, i*height))
    rgba = Image.new('RGBA', atlas.size)
    rgba.putalpha(atlas)
    rgba.save(dest)
    return sorted(polygons), height, left


def face_annunciators(face, fonts, size, place, scale):
    """The Default face's annunciators drawn as the Default face draws them: each text in the face's
    font of its weight (regular unless named; the Voyagers' book) at its size (an em), centred on its box, its baseline half the font's cap height
    below the box's middle. PLACE maps a design point into the display, SCALE is pixels per design
    unit. Returns a display-sized mask, black with coverage as alpha, and each annunciator's index,
    text and box (x, y, w, h) there; None for a face without annunciators."""
    from PIL import ImageFont
    lines = re.findall(r'^annunciator (\d+) (\S+) (\S+) (\S+) (\S+) (\S+) '
                       r'(?:(regular|bold|medium|book) )?(?:yscale (\S+) )?"([^"]*)"', face, re.M)
    if not lines:
        return None
    font_files = dict(re.findall(r'^font (\w+) "([^"]+)"', face, re.M))
    k = 8                                     # supersampling
    width, height = size
    coverage, boxes = Image.new('L', size), []
    for index, ax, ay, aw, ah, em, weight, yscale, text in lines:
        ax, ay, aw, ah, em = map(float, (ax, ay, aw, ah, em))
        font_file = fonts / font_files.get(weight or 'regular', font_files['regular'])
        font = ImageFont.truetype(str(font_file), max(1, round(em*scale*k)))
        cap = -font.getbbox('H', anchor='ls')[1]
        mx, my = place(ax + aw/2, ay + ah/2)
        layer = Image.new('L', (width*k, height*k))
        ImageDraw.Draw(layer).text((mx*k - font.getlength(text)/2, my*k + cap/2), text, font=font,
                                   fill=255, anchor='ls')
        if yscale:
            inverse = 1 / float(yscale)
            layer = layer.transform(layer.size, Image.Transform.AFFINE,
                                    (1, 0, 0, 0, inverse, my*k*(1-inverse)), Image.Resampling.BICUBIC)
        layer = layer.resize(size, Image.Resampling.BOX)
        box = layer.getbbox()
        if not box:
            raise ValueError(f'annunciator {index} "{text}" falls outside the display')
        boxes.append((int(index), text, (box[0], box[1], box[2]-box[0], box[3]-box[1])))
        coverage = ImageChops.lighter(coverage, layer)
    mask = Image.new('RGBA', size, (0, 0, 0, 0))
    mask.putalpha(coverage)
    return mask, boxes


def display_kml(layout, display, face, fonts, folder, rect, led):
    """The KML display: the photo's glass, and in it the Default face's digits, with their outlines and
    their spacing relative to their height. The row is as large as fits the digit box the stock skin's
    layout gives in the photo's glass, and centred in it."""
    old_w, old_h = map(int, re.search(r'\bsize\s+(\d+)\s+(\d+)', display).groups())
    new_x, new_y, right, bottom = rect
    sx, sy = (right-new_x)/old_w, (bottom-new_y)/old_h
    display = re.sub(r'\boffset\s+\d+\s+\d+\s+size\s+\d+\s+\d+',
                     geometry_line(rect) + '\n\ttransparent', display, count=1)
    digits = re.search(r'\bdigits (\d+).*?\bend\b', display, re.S)
    count = int(digits[1])
    glass, cells, (cx, cy, cw, ch) = face_display(face)
    if cells != count:
        raise ValueError(f'the Default face has {cells} digits, the KML {count}')
    size = (right - new_x, bottom - new_y)
    polygons = segment_polygons(face)
    ys = [y for rings in polygons.values() for ring in rings for _, y in ring]
    lo, hi = (min(ys), max(ys)) if led else (min(0, min(ys)), max(ch, max(ys)))
    if layout.stem in voyager_lcd.MODELS:
        # Fit the measured Photo opening independently of the Default glass.
        # KML needs an integer cell advance. Keep the outlines at the uniform
        # fit and centre the subpixel pitch error across the row.
        source_x, source_y, source_scale = voyager_lcd.fit(glass)
        photo_x, photo_y, photo_scale = voyager_lcd.fit((0, 0, *size))
        scale = photo_scale / source_scale
        exact_pitch = cw * scale
        pitch = round(exact_pitch)

        def place(u, v):
            return (photo_x + (u - source_x)*scale, photo_y + (v - source_y)*scale)

        bits, height, left = vector_segments(polygons, scale, pitch, cw, lo, hi, folder / 'segments.png',
                                             fractional=True)
        dx, dy = place(cx + left, cy + lo)
        x = round(dx + (count - 1) * (exact_pitch - pitch) / 2)
        y = round(dy)
        y -= 1
        annunciators = face_annunciators(face, fonts, size, place, scale)
    else:
        if layout.stem == '10':
            # The Photo and Default HP-10 are drawn on canvases of one size, so the digits keep the
            # Default face's size; its wide row does not fit the stock layout's digit box.
            box_x, box_w, box_y, box_h = 0, size[0], 0, size[1]
            scale = 1
        else:
            # The stock layout supplies the digit box for the other Photo faces.
            dw, dh = map(int, re.search(r'\bsize\s+(\d+)\s+(\d+)', digits[0]).groups())
            dx, dy = map(int, re.search(r'\boffset\s+(\d+)\s+(\d+)', digits[0]).groups())
            box_x = round(dx*sx)
            box_w = count * min(round(dw*sx), (size[0]-box_x)//count)
            box_y, box_h = (0, size[1]) if led else (round(dy*sy), round(dh*sy))
            scale = min(box_w/(count*cw), (box_h-2)/(hi-lo))
        pitch = round(cw*scale)
        bits, height, left = vector_segments(polygons, scale, pitch, cw, lo, hi, folder / 'segments.png')
        x = box_x + round((box_w - count*pitch)/2 + left*scale)
        y = box_y + round((box_h - (hi-lo)*scale)/2) - 1
        cell_x = x - left*scale
        cell_y = y + 1 - lo*scale
        annunciators = face_annunciators(face, fonts, size,
                                          lambda u, v: (cell_x + (u-cx)*pitch/cw, cell_y + (v-cy)*scale),
                                          scale)
    display = display.replace(digits[0], f'digits {count} size {pitch} {height} offset {x} {y} end')
    # The block runs to the digits: some stock entries close on a line of their own.
    block = re.search(r'^\s*annunciators\b.*?(?=^\s*digits\b)', display, re.M | re.S)
    if bool(block) != bool(annunciators):
        raise ValueError('the Default face and the KML disagree on annunciators')
    if annunciators:
        mask, boxes = annunciators
        mask.save(folder / 'annunciators.png')
        display = display.replace(block[0], '\tannunciators\n\t\timage "annunciators.png"\n' + ''.join(
            f'\t\tannunciator {i} size {w} {h} offset {bx} {by} end  # {text.replace(voyager_lcd.BATTERY_STAR, "*")}\n'
            for i, text, (bx, by, w, h) in boxes) + '\tend\n\n')
    planes = '\n'.join(f"\t\tsegment '{bit}' color 0 0 0 end" for bit in bits)
    sign = re.search(r'^sign ([a-q])$', face, re.M)     # The leftmost cell's minus
    if sign:
        planes += f"\n\t\tsign '{sign[1]}'"
    return re.sub(r'^\s*segments\b.*?^\s*end[^\n]*',
                  f'\n\tsegments image "segments.png" offset 0 0 size {pitch} {height} alpha\n'
                  f'{planes}\n\tend', display, count=1, flags=re.M | re.S)


def switch_kml(model, folder, number, art, count, default, factor, photo):
    rect = art['box']
    images = art['images']
    if len(images) != count or images.count(None) != 1:
        raise ValueError(f'HP-{model} switch {number}: wrong number of source positions')
    lines = [f'switch {number}', f'  offset {rect[0]} {rect[1]}', f'  default {default}']
    legends = SWITCH_LEGENDS[model][number]
    if model == '65' and number == 1:
        # Firmware position zero is RUN, on the right of the photographed switch.
        legends = legends[::-1]
    for position, (source, box) in enumerate(zip(images, legends, strict=True)):
        name = f'switch-{number}-{position}.png'
        if source is None:
            photo.crop(rect).save(folder / name)
        else:
            path = SWITCH_ART / source
            with Image.open(path) as image:
                if image.size != (rect[2] - rect[0], rect[3] - rect[1]):
                    raise ValueError(f'{path.name}: size differs from its registered crop')
            shutil.copyfile(path, folder / name)
        x, y, right, bottom = scaled(box, factor)
        lines.extend((f'  position {position} image "{name}"',
                      f'    #@switchlabel {x} {y} {right-x} {bottom-y}', '  end'))
    return '\n'.join([*lines, 'end'])


def scaled(box, factor):
    return tuple(round(value * factor) for value in box)


def build_face(model, photo, fit, layout, folder, switch_art, defaults):
    folder.mkdir()
    kml = layout.read_text(encoding='latin1')
    face_folder = defaults / f'{model}-adaptive'
    adaptive = (face_folder / f'{model}.face').read_text(encoding='utf-8')
    global_section = re.search(r'^global\n(.*?)^end', kml, re.S | re.M)[1]
    title = re.search(r'\btitle "([^"]+)"', global_section)[1]
    chunks = [f'global\n  title "{title}"\n  label "{TITLE}"\n  model "{model}"\n'
              f'  image "face.png"\n  image credit "Eric Rechlin"\nend',
              f'background size {photo.width} {photo.height} end']

    factor = photo.width / fit.width

    rect = scaled(fit.display, factor)
    screen = layout.parent.parent / '97/97.kml' if model == '95c' else layout
    screen_kml = screen.read_text(encoding='latin1')
    display = re.search(r'^display\n.*?^end\b[^\n]*', screen_kml, re.M | re.S)[0]
    if model == '95c':
        # The 97 supplies the mask, and the 95C Default face supplies the tint.
        for index, role in ((0, 'bg'), (2, 'fg')):
            rgb = bytes.fromhex(re.search(rf'^color led_{role} #([\da-f]{{6}})', adaptive, re.M)[1])
            display = re.sub(rf'(\bcolor {index} )\d+\s+\d+\s+\d+',
                             r'\g<1>' + ' '.join(map(str, rgb)), display, count=1)
    # A corrected face (CORRECTED_FACES) is finished, its display window included.
    if not fit.lcd and f'HP {model.upper()}.png' not in CORRECTED_FACES:
        background = re.search(r'^\s*color 0\s+(\d+)\s+(\d+)\s+(\d+)', display, re.M)
        clean_led(photo, rect, tuple(map(int, background.groups())))
    # The display is the Default face's: its outlines, size and spacing.
    chunks.append(display_kml(screen, display, adaptive, face_folder, folder, rect, not fit.lcd))
    for name, box in (('paper', fit.paper), ('paperbutton', fit.feed), ('card', fit.card)):
        if box:
            clip = ''
            if name == 'card' and model in CARD_INSETS:
                clip = ' cardclip ' + ' '.join(map(str, scaled(CARD_INSETS[model], factor)))
            if name == 'card' and model == '65':
                clip += ' #@cardscale 99\n'
            chunks.append(f'{name} {geometry_line(scaled(box, factor))}{clip} end')

    switches = {}
    for number, body in re.findall(r'^switch (\d+)\n(.*?)^end', kml, re.M | re.S):
        positions = len(re.findall(r'^\s*position\s+\d+', body, re.M))
        default = int(re.search(r'\bdefault\s+(\d+)', body)[1])
        switches[int(number)] = (positions, default)
    for number, positions, default in re.findall(r'^switch (\d+) (?:[\d.]+ ){4}(\d+) (\d+)', adaptive, re.M):
        switches[int(number)] = (int(positions), int(default))
    if switch_art and switch_art['size'] != list(photo.size):
        raise ValueError(f'HP-{model}: switch art is registered to different face dimensions')
    art_by_switch = {int(n): art for n, art in switch_art.get('switches', {}).items()}
    if art_by_switch.keys() != SWITCH_LEGENDS.get(model, {}).keys() or not art_by_switch.keys() <= switches.keys():
        raise ValueError(f'HP-{model}: switch art and layout have different switches')
    for number, art in sorted(art_by_switch.items()):
        count, default = switches[number]
        chunks.append(switch_kml(model, folder, number, art, count, default, factor, photo))

    for source, target in zip(key_banks(model, layout, kml, adaptive), fit.banks, strict=True):
        for code, box in fit_keys(source, target, factor):
            chunks.append(f'button {code} {geometry_line(box)} end')
    chunks.extend(line.strip() for line in kml.splitlines() if line.lstrip().startswith('scancode '))
    (folder / f'{model}.kml').write_text('\n'.join(chunks) + '\n', encoding='latin1')
    photo.save(folder / 'face.png')


def build_hp75_face(photo, folder, defaults):
    """The HP-75C: its keys from tools/hp75_face_geometry.py, measured on this photograph, which
    needs no fitting. Its display is the Default face's (defaults/75c-adaptive/75c.face, in the
    photograph's pixels): the dot matrix at its place and in its colors (Emu71+'s KML "matrix
    COLS ROWS size W H"), and its annunciators' text, place, size and bold font."""
    from PIL import ImageFont
    folder.mkdir()
    if photo.size != HP75.SIZE:
        raise ValueError(f'{HP75.PHOTO}: {photo.size}, measured on {HP75.SIZE}')
    face_folder = defaults / '75c-adaptive'
    adaptive = (face_folder / '75c.face').read_text(encoding='utf-8')
    if not re.search(rf'^size {photo.width} {photo.height}$', adaptive, re.M):
        raise ValueError('the HP-75C Default face is not in the photograph\'s pixels')
    *place, background, ink = re.search(
        r'^display (\d+) (\d+) (\d+) (\d+) #([\da-f]{6}) #([\da-f]{6})$', adaptive, re.M).groups()
    x, y, w, h = map(int, place)
    cols, rows = map(int, re.search(r'^matrix (\d+) (\d+)$', adaptive, re.M).groups())
    annunciators = [(int(n), text, tuple(map(float, box)), float(em)) for n, *box, em, text in
                    re.findall(r'^annunciator (\d+) (\S+) (\S+) (\S+) (\S+) (\S+) bold "([^"]*)"$',
                               adaptive, re.M)]
    bold = face_folder / re.search(r'^font bold "([^"]+)"$', adaptive, re.M)[1]
    # FreeType's hinter sets its blue zones from the glyphs a font has, so a font that gains letters (the HP-75
    # overlays' lowercase) would move the capitals by a pixel. The mask is drawn from the font as the face's own
    # text uses it, as the reviewed Photo 0.8 pictures were.
    bold = face_fonts.face_text_font(bold, adaptive)
    # The KML display holds the matrix and the annunciators below it.
    area = (x, y, w, max(h, math.ceil(max(by + bh for _, _, (_, by, _, bh), _ in annunciators)) - y))
    coverage, boxes = Image.new('L', area[2:]), []
    for number, text, (ax, ay, aw, ah), em in annunciators:
        # Drawn 8 times over and reduced, centered on its box as the Default face centers it.
        bold.seek(0)
        font = ImageFont.truetype(bold, round(em * 8))
        layer = Image.new('L', (area[2] * 8, area[3] * 8))
        ImageDraw.Draw(layer).text(((ax - x + aw / 2) * 8, (ay - y + ah / 2) * 8), text, font=font,
                                   fill=255, anchor='mm')
        layer = layer.resize(area[2:], Image.Resampling.BOX)
        bx0, by0, bx1, by1 = layer.getbbox()
        boxes.append((number, text, (bx0, by0, bx1 - bx0, by1 - by0)))
        coverage = ImageChops.lighter(coverage, layer)
    mask = Image.new('RGBA', area[2:], (0, 0, 0, 0))
    mask.putalpha(coverage)
    mask.save(folder / 'annunciators.png')
    lines = [f'global\n  title "{model_title("75c")}"\n  label "{TITLE}"\n  model "75c"\n'
             f'  image "face.png"\n  image credit "Eric Rechlin"\nend',
             f'background size {photo.width} {photo.height} end',
             'display\n'
             f'\toffset {x} {y} size {area[2]} {area[3]}\n'
             '\ttransparent\n'
             f'\tmatrix {cols} {rows} size {w} {h}\n'
             f'\tcolor 0 {" ".join(map(str, bytes.fromhex(background)))}  # the default face\'s glass\n'
             f'\tcolor 1 {" ".join(map(str, bytes.fromhex(ink)))}  # its dots\n'
             '\tannunciators\n\t\timage "annunciators.png"\n' +
             ''.join(f'\t\tannunciator {n} size {bw} {bh} offset {bx} {by} end  # {text}\n'
                     for n, text, (bx, by, bw, bh) in boxes) +
             '\tend\nend']
    for key in HP75.KEYS:
        kx, ky, kw, kh = key.box
        # The hit area: the key's top and its lit edges, a pixel beyond the dark top it was
        # measured by.
        box = (math.floor(kx) - 2, math.floor(ky) - 2, math.ceil(kx + kw) + 2, math.ceil(ky + kh) + 2)
        lines.append(f'button {key.code} {geometry_line(box)} end  # {key.name}')
    (folder / '75c.kml').write_text('\n'.join(lines) + '\n', encoding='latin1')
    photo.save(folder / 'face.png')


def convert(sources, dest, defaults, inputs=None):
    dest.mkdir(parents=True)
    blobs = json.loads(BLOBS.read_text())
    names = {f'HP {model.upper()}.png' for model in PHOTOS} | set(MEASURED.values())
    if names != blobs.keys():
        raise ValueError('Photo mapping and pinned source inventory differ')
    manifest = ET.Element('faceplate-pac', version='1', id='photo', title=TITLE)
    photos = {}
    for model in PHOTOS:
        name = f'HP {model.upper()}.png'
        photos[model] = photo_image(name, sources, blobs[name], inputs)
    switch_art = json.loads((SWITCH_ART / 'switches.json').read_text())
    for model, fit in sorted(PHOTOS.items()):
        layout, = (ROOT / 'nui').glob(f'**/{model}.kml')
        folder = dest / f'{model}-photo'
        photo = photos.pop(model)
        build_face(model, photo, fit, layout, folder, switch_art.get(model, {}), defaults)
        ET.SubElement(manifest, 'face', model=model)
    for model, name in sorted(MEASURED.items()):
        build_hp75_face(photo_image(name, sources, blobs[name], inputs), dest / f'{model}-photo', defaults)
        ET.SubElement(manifest, 'face', model=model)
    ET.indent(manifest)
    ET.ElementTree(manifest).write(dest / 'manifest.xml', encoding='utf-8', xml_declaration=True)
    (dest / 'README.txt').write_text(
        f'Photo faceplate pac for Nonpareil+\n\n'
        'Photos courtesy of Eric Rechlin. HP supplied the publicity photos to Eric in the 1990s.\n'
        'Eric took the photo of the HP-95C and prepared all the photos for use as faceplates.\n\n'
        'The HP-75C photo comes from his Real Calcs. Its gray background\n'
        'is made transparent; its keys and display are measured on it.\n'
        f'Alpha-aware area resampling caps each face at {MAX_EDGE:,} pixels on the long edge and\n'
        f'{MAX_PIXELS:,} pixels in area. The pack uses PNG for the cases and keys. The antialiased\n'
        'digits are the Default faces’ vector displays.\n'
        'With slider legend support in the app, tap a printed position to select it. To turn power off,\n'
        'slide the switch to OFF.\n'
        'See COPYING for the layout code license and CREDITS for additional attributions.\n\n'
        'Extract the ZIP beside the Windows executable or web index.html. On Linux and\n'
        'macOS, extract it into the Nonpareil+ data folder. The default locations are\n'
        '  Linux  ~/.local/share/nonpareil-plus/Nonpareil+\n'
        '  macOS  ~/Library/Application Support/nonpareil-plus/Nonpareil+\n'
        'On Android, install the companion APK alongside Nonpareil+.\n'
        'Reopen the app or reload the page and choose Photo for the model.\n',
        encoding='utf-8')
    (dest / 'SOURCE-COMMIT').write_text(REVISION + '\n')


def verify_photo_assets(folder):
    """Keep all packaged layouts and images identical to the reviewed Photo 0.8 assets."""
    expected = {}
    for line in PHOTO_BASELINE.read_text().splitlines():
        digest, name = line.split('  ', 1)
        expected[name] = digest
    actual = {
        path.relative_to(folder).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
        for path in folder.rglob('*')
        if path.is_file() and path.name not in ('README.txt', 'SOURCE-COMMIT')
    }
    if actual != expected:
        differences = sorted(name for name in actual.keys() | expected.keys()
                             if actual.get(name) != expected.get(name))
        raise ValueError('Photo assets differ from 0.8: ' + ', '.join(differences))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--photos', type=Path, help='read the Real Calcs originals from another folder than upstream/photos')
    parser.add_argument('--source', action='store_true', help='also write the pac source ZIP')
    parser.add_argument('--android-sdk', type=Path)
    args = parser.parse_args()
    if not BLOBS.is_file() or not (SWITCH_ART / 'switches.json').is_file():
        parser.error('Photo inputs are available in Git or the separate Photo source ZIP')
    photos = args.photos
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        upstream = root / 'source-inputs' if args.source else None
        folder = root / 'assets/faceplate-pacs/photo'
        convert(photos, folder, DEFAULT_FACES,
                upstream / 'photos' if upstream is not None else None)
        verify_photo_assets(folder)
        package(root, args.output, pac='photo', name='nonpareil-faceplates-photo', title=APP_LABEL,
                sdk=args.android_sdk, source=args.source, upstream=upstream)


if __name__ == '__main__':
    main()
