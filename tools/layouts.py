#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate opposite-orientation KML layouts for prepared calculator bundles.

Reads a prepared model directory (KML + NCD + PNGs as produced by
tools/prepare_models.py) and emits a variant directory <model>-<variant>/
holding <model>.kml with physical keyboard banks re-flowed for the
opposite orientation, plus generated background art, key art and the copied
NCD. Because the KML and NCD basenames equal the stock model's, calculator
state files are interchangeable between the stock skin and every variant,
and the variant directory can never be mistaken for a selectable model
(which requires <dir>/<dir>.kml).

Handles the KML button forms found in the tree: art keys
(button N image "k.png" offset x y end) and drawn keys
(button N [attrs] offset x y end). Key codes, scancode mapping, LCD
segment definitions are preserved; HP41 display-space geometry is enlarged
uniformly with its annunciators.
Derived art is built from the model's GPL-2 skin images and carries the same
license; provenance is recorded in a KML comment.
"""
import re
from prepared_tree import link_firmware
import shutil
from pathlib import Path

from PIL import Image, ImageDraw

BUTTON = re.compile(
    r'^(button\s+\S+\s+image\s+"([^"]+)"\s+)(offset\s+\d+\s+\d+\s+)(.*\bend\b.*)$', re.M)
BUTTON_PLAIN = re.compile(
    r'^(button\s+\S+\s+)(.*?)(offset\s+\d+\s+\d+\s+)(.*\bend\b.*)$', re.M)
SWITCH_OFFSET = re.compile(r'^(switch\s+\d+\s*\n\s*offset\s+)(\d+\s+\d+)(.*)$', re.M)
DISPLAY = re.compile(r'^display\s*\n\s*offset\s+(\d+)\s+(\d+)\s*\n\s*size\s+(\d+)\s+(\d+)', re.M)
GLOBAL_IMAGE = re.compile(r'^\s*image\s+"([^"]+)"', re.M)


def parse_ints(text, count):
    values = [int(v) for v in text.split()]
    if len(values) != count:
        raise ValueError(f'expected {count} integers, got {text!r}')
    return values


def read_layout(kml_path):
    """Returns (text, display_offset, display_size, buttons, switches).

    buttons: dict(head, image or None, old offset, tail) in reading order.
    head includes the button id and any attributes preceding the offset
    (minus the image token, which is re-emitted after scaling decisions).
    """
    text = kml_path.read_text()
    display = DISPLAY.search(text)
    if not display:
        raise ValueError(f'{kml_path}: no display block')
    display_offset = (int(display.group(1)), int(display.group(2)))
    display_size = (int(display.group(3)), int(display.group(4)))
    buttons = []
    seen = set()
    for match in BUTTON.finditer(text):
        head = re.sub(r'image\s+"[^"]+"\s*$', '', match.group(1))
        buttons.append({'head': head, 'image': match.group(2),
                        'old': parse_ints(' '.join(match.group(3).split()[1:]), 2),
                        'tail': match.group(4)})
        seen.add(match.group(0))
    for match in BUTTON_PLAIN.finditer(text):
        if match.group(0) in seen:
            continue
        head = match.group(1) + match.group(2)
        image = re.search(r'image\s+"([^"]+)"\s*', head)
        if image:
            head = head[:image.start()] + head[image.end():]
        buttons.append({'head': head, 'image': image[1] if image else None,
                        'old': parse_ints(' '.join(match.group(3).split()[1:]), 2),
                        'tail': match.group(4)})
    if not buttons:
        raise ValueError(f'{kml_path}: no buttons')
    switches = [{'old': parse_ints(m.group(2), 2)}
                for m in SWITCH_OFFSET.finditer(text)]
    return text, display_offset, display_size, buttons, switches


def background_name(text):
    match = GLOBAL_IMAGE.search(text)
    return match.group(1) if match else None


def source_canvas(text, model_dir):
    name = background_name(text)
    if not name or not (model_dir / name).exists():
        raise ValueError(f'{model_dir}: cannot size background')
    with Image.open(model_dir / name) as image:
        return image.size


def key_size(button, model_dir):
    if button['image']:
        with Image.open(model_dir / button['image']) as image:
            return image.size
    match = re.search(r'\bsize\s+(\d+)\s+(\d+)', button['head'] + ' ' + button['tail'])
    if not match:
        raise ValueError('drawn key has no size')
    return tuple(map(int, match.groups()))


def card_band(model, keys):
    """The card band above the A-E keys (x, y, w, h), in the keys' own
    coordinates: np_card_geometry_make (native/card_presentation.c) scaled
    from each model's stock pitch, so any skin with a regular A-E bank gets
    the band every frontend draws."""
    unit, band, margin, stock_width = {
        '65': (54, 51, 16, 293), '67': (48, 45, 9, 246), '97': (39, 37, 19, 227)
    }[model]
    x0, y0 = keys[0][0], keys[0][1]
    pitch = keys[1][0] - x0
    gap = max(1, (4 * pitch + unit // 2) // unit)
    height = (band * pitch + unit // 2) // unit
    left = x0 - (margin * pitch + unit // 2) // unit
    width = (stock_width * pitch + unit // 2) // unit
    return max(0, left), y0 - gap - height, width, height


def host_keys(text, buttons):
    """Resolve existing host mappings to physical buttons; never invent keycodes."""
    by_id = {int(re.search(r'button\s+(-?\d+)', b['head'])[1]): b for b in buttons}
    keys = {}
    for match in re.finditer(r'scancode\s+(?:"([^"\n]+)"|(\d+))\s+map\s+0\s+(-?\d+)', text):
        name = match[1] if match[1] is not None else chr(int(match[2]))
        if int(match[3]) in by_id:
            keys[name] = by_id[int(match[3])]
    return keys


def keyboard_banks(text, ordered, model_dir, orientation):
    """Translate whole physical keyboard banks, preserving rows and key shapes.

    Tall HP keyboards split above the numeric rows; wide Topcat keyboards split
    left of the numeric bank. Includes operators and ENTER in their stock group.
    """
    digits = host_keys(text, ordered)
    if not all(str(i) in digits for i in range(10)):
        raise ValueError(f'{model_dir.name}: incomplete digit mappings')
    # A key belongs to the bank its centre lies in: an operator key a little
    # taller than the digit keys of its row (the photo-based HP-35) starts
    # above the digits' top edge but is still in their row.
    if orientation == 'landscape':
        cut = min(digits[str(i)]['old'][1] for i in range(1, 10))
        groups = [[b for b in ordered if (b['old'][1] + key_size(b, model_dir)[1] / 2 < cut) == upper]
                  for upper in (True, False)]
    else:
        cut = min(digits[str(i)]['old'][0] for i in range(10))
        groups = [[b for b in ordered if (b['old'][0] + key_size(b, model_dir)[0] / 2 < cut) == left]
                  for left in (True, False)]
    if not all(groups):
        raise ValueError(f'{model_dir.name}: cannot separate physical keyboard banks')
    banks = []
    for group in groups:
        left = min(b['old'][0] for b in group) - 6
        top = min(b['old'][1] for b in group) - (24 if model_dir.name == '67' else 18)
        right = max(b['old'][0] + key_size(b, model_dir)[0] for b in group) + 6
        # Legends below the last key row. The generated 0.14 faces end the
        # crop above their brand line: the HP-10 and HP-65 have no legends
        # there, the HP-67 one row of gold/blue legends.
        # The Classic and Woodstock faces
        # have nothing printed below their last row either.
        below = {'10': 6, '65': 6, '67': 14,
                 **dict.fromkeys(('35', '35-early', '45', '45-early', '55', '80',
                                  '21', '22', '25', '25c', '27', '29c'), 6)}.get(model_dir.name, 24)
        bottom = max(b['old'][1] + key_size(b, model_dir)[1] for b in group) + below
        # Never duplicate a neighboring bank's key in a legend crop.
        for b in ordered:
            if b in group:
                continue
            x, y = b['old']; w, h = key_size(b, model_dir)
            if y < top + 18 and x < right and x + w > left:
                top = max(top, min(y + h, top + 18))
        banks.append({'keys': group, 'box': (max(0, left), max(0, top), right, bottom)})
    display = DISPLAY.search(text)
    display_bottom = int(display[2]) + int(display[4])
    canvas_w, canvas_h = source_canvas(text, model_dir)
    for bank in banks:
        left, top, right, bottom = bank['box']
        bank['box'] = (left, max(top, display_bottom), min(right, canvas_w), min(bottom, canvas_h))
    if orientation == 'portrait':
        # Desktop function legends can extend right of the last key face.
        left, top, _, bottom = banks[0]['box']
        banks[0]['box'] = (left, top, cut - 6, bottom)
        if model_dir.name == '97':
            # PRINT: SPACE belongs to the numeric bank but begins left of its
            # first key. Split in the empty key gap, preserving the full legend.
            # The stock overlay ends NORM before x250 and starts PRINT at
            # x257. Overlap only this blank gutter, never a key or legend.
            banks[0]['box'] = (left, top, 257, bottom)
            _, top, right, bottom = banks[1]['box']
            banks[1]['box'] = (250, top, right, bottom)
    if orientation == 'landscape':
        first_numeric = min(b['old'][1] for b in groups[1])
        last_function = max(b['old'][1] + key_size(b, model_dir)[1] for b in groups[0])
        # HP-67 prints its shifted legends below each key (including ENTER),
        # so that bank keeps the whole intervening legend row. Other families
        # split the gap between below-key and above-key legends.
        boundary = first_numeric - 6 if model_dir.name == '67' else (first_numeric + last_function)//2
        left, top, right, _ = banks[0]['box']
        banks[0]['box'] = (left, top, right, boundary)
        left, _, right, bottom = banks[1]['box']
        banks[1]['box'] = (left, boundary, right, bottom)
    return banks


def generate(model_dir, orientation, variant=None, columns=None, scale=None):
    """Writes <model>-<variant>/ beside model_dir; returns a manifest dict."""
    if orientation not in ('portrait', 'landscape'):
        raise ValueError('orientation must be portrait or landscape')
    model = model_dir.name
    variant = variant or orientation
    kml_path = model_dir / f'{model}.kml'
    text, display_offset, display_size, buttons, switches = read_layout(kml_path)
    paper = re.search(r'(?m)^paper\s+offset\s+(\d+)\s+(\d+)\s+size\s+(\d+)\s+(\d+)\s+end\s*$', text)
    if paper:
        text = text[:paper.start()] + text[paper.end():]
    stock = source_canvas(text, model_dir)
    if (stock[0] > stock[1]) != (orientation == 'portrait'):
        raise ValueError(f'{model}: {orientation} variant of a {stock[0]}x{stock[1]} skin '
                         f'is not the opposite orientation')

    ordered = sorted(buttons, key=lambda b: (b['old'][1], b['old'][0]))
    xs = sorted({b['old'][0] for b in ordered})
    ys = sorted({b['old'][1] for b in ordered})
    # Preserve the Voyager's numeric block, shift legends and double-height
    # ENTER: stack its two five-column keyboard banks, rather than flattening
    # every key into an unrelated four-column grid.
    voyager = orientation == 'portrait' and len(xs) == 10 and len(ys) == 4 and not switches and columns in (None, 5)
    # The 0.14 HP-10 face has the real keyboard (two banks of different key
    # sizes), so it reflows by physical banks like the other models.
    hp10 = False
    watch = model == '01'
    banks = None if voyager or hp10 or watch else keyboard_banks(text, ordered, model_dir, orientation)
    card_model = model in ('65', '67', '97')
    if card_model:
        # Keep the canonical switch-to-A/E region intact, including its card
        # band. The source generator owns the dimensions and function labels.
        left, top, right, bottom = banks[0]['box']
        # Model-specific printed switch legends need this headroom; avoid
        # duplicating the source display's decorative bezel above the strip.
        headroom = {'65': 4, '67': 8, '97': 16}[model]
        top = max(display_offset[1]+display_size[1], min(s['old'][1] for s in switches)-headroom)
        banks[0]['box'] = (0, top, stock[0] if orientation == 'landscape' else right, bottom)
    art_buttons = [b for b in ordered if b['image']]
    if art_buttons:
        with Image.open(model_dir / art_buttons[0]['image']) as first:
            base_w, base_h = first.size
    else:
        # Drawn keys carry no art; their size attribute defines the key.
        sizes = [tuple(int(v) for v in m.groups())
                 for b in ordered
                 for m in [re.search(r'\bsize\s+(\d+)\s+(\d+)', b['head'] + ' ' + b['tail'])] if m]
        if not sizes:
            raise ValueError(f'{model_dir}: no key art or size attribute to measure')
        base_w, base_h = max(sizes, key=lambda wh: wh[0] * wh[1])
        if hp10:
            base_w = min(w for w, h in sizes)
    if watch:
        columns = 4
    if banks and scale is None:
        scale = 2
    if columns is None:
        columns = 5 if voyager else 6 if orientation == 'portrait' else min(10, max(5, -(-len(ordered) // 5)))
    if scale is None and voyager:
        scale = 1
    if scale is None and hp10:
        scale = 1
    if scale is None:
        room = 900 if orientation == 'portrait' else 1080
        scale = 1
        for candidate in (3, 2):
            pitch = base_w * candidate + max(10, base_w * candidate // 3)
            if columns * pitch <= room:
                scale = candidate
                break
    key_w, key_h = base_w * scale, base_h * scale
    gap_x, gap_y = max(10, key_w // 3), max(20 * scale, key_h // 3)
    if hp10:
        gap_x, gap_y = 10 * scale, 18 * scale
    legend_h = 0 if voyager or hp10 or banks else 18 * scale
    pitch_x, pitch_y = key_w + gap_x, key_h + gap_y
    rows = -(-len(ordered) // columns)
    grid_w = columns * pitch_x - gap_x
    grid_h = rows * pitch_y - gap_y
    if hp10:
        # Keep the adding-machine keypad intact on the right, including its
        # double-width zero; put the two function rows in a separate left bank.
        left_bank_w = 5 * pitch_x - gap_x
        right_bank_x = left_bank_w + 36 * scale
        grid_w = right_bank_x + 4 * pitch_x - gap_x
        grid_h = 4 * pitch_y - gap_y
        rows, columns = 4, 9
    if voyager:
        bank_x, bank_y = xs[0] - 8, ys[0] - 18
        bank_w, bank_h = xs[5] - xs[0], (ys[1] - ys[0]) * 4
        bank_gap = 12 * scale
        grid_w, grid_h = bank_w * scale, 2 * bank_h * scale + bank_gap
        rows = 8

    if banks:
        gap = 28 * scale
        cursor = 0
        for bank in banks:
            left, top, right, bottom = bank['box']
            bank['width'], bank['height'] = (right-left)*scale, (bottom-top)*scale
            bank['offset'] = (cursor, 0) if orientation == 'landscape' else (0, cursor)
            cursor += (bank['width'] if orientation == 'landscape' else bank['height']) + gap
        grid_w = cursor-gap if orientation == 'landscape' else max(b['width'] for b in banks)
        grid_h = max(b['height'] for b in banks) if orientation == 'landscape' else cursor-gap
        rows = max(len({k['old'][1] for k in b['keys']}) for b in banks)
        columns = max(len({k['old'][0] for k in b['keys']}) for b in banks)

    margin = 18
    paper_band = 100 if paper else 0
    display_gap = 16  # LCD-to-key clearance; no redundant model-title strip
    # HP-10's tall controls fit below the shorter function bank.
    switch_band = 0
    if switches and not hp10 and not card_model:
        strip_top = max(display_offset[1]+display_size[1], min(s['old'][1] for s in switches)-16)
        strip_right = stock[0] if orientation == 'landscape' else min(stock[0], max(s['old'][0] for s in switches)+90)
        first_key = min(b['old'][1] for b in ordered if b['old'][0] < strip_right and b['old'][1] > strip_top)
        strip_bottom = min(max(s['old'][1] for s in switches)+28, first_key-18)
        switch_band = (strip_bottom-strip_top+24)*scale
    width = max(display_size[0] + 48, grid_w + 2 * margin,
                320 if orientation == 'portrait' else 640)
    height = paper_band + margin + 10 + display_size[1] + display_gap + legend_h + grid_h + switch_band + margin
    if orientation == 'landscape':
        width = max(width, int(height * 1.55))
    display_x = (width - display_size[0]) // 2
    display_y = paper_band + margin + 10
    grid_x = (width - grid_w) // 2
    grid_y = display_y + display_size[1] + display_gap + legend_h
    display_scale = 2 if model in ('41c', '41cv', '41cx') and orientation == 'landscape' else 1
    if display_scale == 2:
        # A single right column holds the enlarged LCD and intact numeric bank.
        # Align actual key faces, not crops with unequal bottom legend margins.
        left_bank, right_bank = banks
        column_width = max(right_bank['width'], display_size[0] * display_scale)
        gap = 28 * scale
        grid_w = left_bank['width'] + gap + column_width
        grid_x = margin
        grid_y = margin
        bottoms = [max(k['old'][1] + key_size(k, model_dir)[1] for k in b['keys'])
                   - b['box'][1] for b in banks]
        numeric_y = display_size[1] * display_scale + 24
        baseline = max(bottoms[0] * scale, numeric_y + bottoms[1] * scale)
        left_bank['offset'] = (0, baseline - bottoms[0] * scale)
        right_bank['offset'] = (left_bank['width'] + gap + (column_width-right_bank['width'])//2,
                                baseline - bottoms[1] * scale)
        grid_h = max(b['offset'][1] + b['height'] for b in banks)
        width, height = grid_w + 2*margin, grid_h + 2*margin
        display_x = grid_x + left_bank['width'] + gap + (column_width-display_size[0]*2)//2
        display_y = margin
    wells = [(grid_x + c * pitch_x, grid_y + r * pitch_y)
             for r in range(rows) for c in range(columns)][:len(ordered)]
    if hp10:
        wells = []
        for button in ordered:
            x, y = button['old']
            col, row = xs.index(x), ys.index(y)
            wells.append((grid_x + (right_bank_x if row >= 2 else 0) + col * pitch_x,
                          grid_y + (row - 2 if row >= 2 else row) * pitch_y))
    if voyager:
        wells = []
        for button in ordered:
            x, y = button['old']
            bank = int(x >= xs[5])
            wells.append((grid_x + (x - bank_x - bank * bank_w) * scale,
                          grid_y + (y - bank_y) * scale + bank * (bank_h * scale + bank_gap)))
    if banks:
        wells = []
        for button in ordered:
            bank = next(b for b in banks if button in b['keys'])
            left, top, _, _ = bank['box']
            bx, by = bank['offset']
            wells.append((grid_x+bx+(button['old'][0]-left)*scale,
                          grid_y+by+(button['old'][1]-top)*scale))
    if watch:
        mapped = host_keys(text, ordered)
        # Conventional numeric block; the remaining watch functions stay in
        # their original reading order in the three rows above it.
        labels = ['7','8','9','slash','4','5','6','asterisk',
                  '1','2','3','minus','0','period','equal','plus']
        numeric = [mapped[label] for label in labels]
        functions = [b for b in ordered if b not in numeric]
        watch_order = functions + numeric
        wells = [(grid_x+(watch_order.index(b)%4)*pitch_x,
                  grid_y+(watch_order.index(b)//4)*pitch_y) for b in ordered]

    switch_positions = []
    switch_crop = None
    if card_model:
        left, top, _, _ = banks[0]['box']
        bx, by = banks[0]['offset']
        switch_positions = [(grid_x+bx+(s['old'][0]-left)*scale,
                             grid_y+by+(s['old'][1]-top)*scale) for s in switches]
    elif switches:
        sy = grid_y + (2 * pitch_y if hp10 else grid_h) + 24 * scale
        if hp10:
            switch_positions = [(grid_x + i * 84 * scale, sy) for i in range(len(switches))]
        else:
            # Move the complete physical control strip, including labels to
            # the left of sliders and vertically arranged Topcat switches.
            top = max(display_offset[1]+display_size[1], min(s['old'][1] for s in switches)-16)
            right = stock[0] if orientation == 'landscape' else min(stock[0], max(s['old'][0] for s in switches)+90)
            first_key = min(b['old'][1] for b in ordered if b['old'][0] < right and b['old'][1] > top)
            bottom = min(max(s['old'][1] for s in switches)+28, first_key-18)
            switch_crop = (0, top, right, bottom)
            switch_positions = [(grid_x+s['old'][0]*scale, sy+(s['old'][1]-top)*scale) for s in switches]


    out_dir = model_dir.parent / f'{model}-{variant}'
    out_dir.mkdir(exist_ok=True)

    background = background_name(text)
    with Image.open(model_dir / background) as source:
        face = source.convert('RGBA')
        corner = source.convert('RGB').getpixel((2, 2))
    overlay = re.search(r'(?im)^\s*overlay\s+default\s+image\s+"([^"]+)"', text)
    if overlay and (model_dir / overlay.group(1)).exists():
        with Image.open(model_dir / overlay.group(1)) as layer:
            face.alpha_composite(layer.convert('RGBA'))
    for button in art_buttons:
        with Image.open(model_dir / button['image']) as layer:
            face.alpha_composite(layer.convert('RGBA'), button['old'])
    # Every key, at its new place and size, must lie inside the canvas (and,
    # for physical banks, inside its bank's crop): fail here, at generation,
    # not later in layout-render.
    for button, (x, y) in zip(ordered, wells):
        bw, bh = key_size(button, model_dir) if banks else (base_w, base_h)
        code = re.search(r'button\s+(-?\d+)', button['head'])[1]
        if x < 0 or y < 0 or x + bw * scale > width or y + bh * scale > height:
            raise ValueError(f'{model}-{variant}: key {code} at {x},{y} size {bw * scale}x{bh * scale} '
                             f'is outside the {width}x{height} canvas')
        if banks:
            bank = next(b for b in banks if button in b['keys'])
            left, top, right, bottom = bank['box']
            ox, oy = button['old']
            if ox < left or oy < top or ox + bw > right or oy + bh > bottom:
                raise ValueError(f'{model}-{variant}: key {code} at {ox},{oy} size {bw}x{bh} '
                                 f'is outside its bank {bank["box"]}')
    panel = tuple(min(255, c + 12) for c in corner)
    art = Image.new('RGB', (width, height), (24, 24, 26))
    draw = ImageDraw.Draw(art)
    draw.rounded_rectangle((6, 6, width - 7, height - 7), radius=14, fill=panel)
    draw.rounded_rectangle((display_x - 8, display_y - 8,
                            display_x + display_size[0]*display_scale + 7,
                            display_y + display_size[1]*display_scale + 7),
                           radius=6, fill=(16, 16, 18))
    for button, (x, y) in zip(ordered, wells):
        bw, bh = key_size(button, model_dir) if banks else (base_w, base_h)
        draw.rounded_rectangle((x - 3, y - 3, x + bw*scale + 2, y + bh*scale + 2),
                               radius=6, fill=tuple(max(0, c - 10) for c in panel))
    # Carry the stock display region (frame, printed annunciator glyphs on
    # models without an explicit annunciator image, LCD surround) into the
    # panel at the new offset. HP41 annunciator ink is enlarged by exact
    # integer replication; live digits are rasterized from unchanged segments.
    stock_offset = DISPLAY.search(text)
    sx, sy = int(stock_offset.group(1)), int(stock_offset.group(2))
    sw, sh = int(stock_offset.group(3)), int(stock_offset.group(4))
    art.paste(face.crop((sx, sy, sx + sw, sy + sh)).resize(
        (sw*display_scale, sh*display_scale), Image.Resampling.NEAREST), (display_x, display_y))
    # Preserve the printed legends adjacent to each physical switch.
    # Crop only its control row, not the following keyboard row.
    if switch_crop:
        region = face.crop(switch_crop)
        region = region.resize((region.width*scale, region.height*scale), Image.LANCZOS)
        art.paste(region, (grid_x, grid_y + grid_h + 24*scale))
    if not voyager and not hp10 and not banks:
        # Shift legends often belong to the faceplate/overlay, not the key
        # PNG. Keep their strip above each reflowed key in the reserved gap.
        old_boxes = []
        for button in ordered:
            if button['image']:
                with Image.open(model_dir / button['image']) as key:
                    bw, bh = key.size
            else:
                match = re.search(r'\bsize\s+(\d+)\s+(\d+)', button['head'] + ' ' + button['tail'])
                bw, bh = map(int, match.groups())
            old_boxes.append((*button['old'], bw, bh))
        for button, (px, py) in zip(ordered, wells):
            if button['image']:
                with Image.open(model_dir / button['image']) as key:
                    old_width = key.width
            else:
                match = re.search(r'\bsize\s+(\d+)\s+(\d+)', button['head'] + ' ' + button['tail'])
                old_width = int(match.group(1))
            x, y = button['old']
            top = max(0, y - 18)
            # Do not bring along the LCD or a preceding row's key artwork.
            for bx, by, bw, bh in [(*display_offset, *display_size), *old_boxes]:
                if by < y and bx < x + old_width + 4 and bx + bw > x - 4:
                    top = max(top, min(y, by + bh))
            if top < y:
                strip = face.crop((x - 4, top, x + old_width + 4, y))
                strip = strip.resize((key_w + 8 * scale, (y - top) * scale), Image.LANCZOS)
                art.paste(strip, (px - 4 * scale, py - strip.height))
    if voyager:
        for bank in range(2):
            x = bank_x + bank * bank_w
            patch = face.crop((x, bank_y, x + bank_w, bank_y + bank_h))
            patch = patch.resize((bank_w * scale, bank_h * scale), Image.LANCZOS)
            art.paste(patch, (grid_x, grid_y + bank * (bank_h * scale + bank_gap)))
    if banks:
        for bank in banks:
            patch = face.crop(bank['box']).resize((bank['width'], bank['height']), Image.LANCZOS)
            bx, by = bank['offset']
            art.paste(patch, (grid_x+bx, grid_y+by))
    art_name = f'{model}-{variant}-background.png'
    art.save(out_dir / art_name)

    manifest = {'model': model, 'variant': variant, 'canvas': [width, height],
                'rows': rows, 'columns': columns, 'keys': len(ordered),
                'orientation': orientation,
                'display_label': 'Horizontal' if orientation == 'landscape' else 'Vertical',
                'layout_style': 'physical-banks' if banks else 'voyager-banks' if voyager else 'numeric-banks',
                'files': [f'{model}.kml', f'{model}.ncd', art_name]}
    if card_model:
        # Metadata describes the actual source-aligned card band in canvas
        # pixels. Consumers can use these cells rather than screen fifths.
        function_keys = [next(b for b in ordered if int(re.search(r'button\s+(-?\d+)', b['head'])[1]) == key)
                         for key in range(11, 16)]
        bank = banks[0]
        left, top, _, _ = bank['box']
        bx, by = bank['offset']
        band_left, band_top, band_width, band_height = card_band(model, [
            (b['old'][0], b['old'][1], *key_size(b, model_dir)) for b in function_keys])
        band_right = band_left + band_width
        manifest['card_band'] = [grid_x+bx+(band_left-left)*scale,
                                 grid_y+by+(band_top-top)*scale,
                                 (band_right-band_left)*scale, band_height*scale]
        manifest['card_function_centers'] = [
            grid_x+bx+(b['old'][0]-left)*scale+key_size(b, model_dir)[0]*scale//2
            for b in function_keys]
    # Every image/bitmap reference anywhere in the file (switch positions,
    # annunciators, keys) must exist in the variant directory; comments are
    # stripped and keywords are case-insensitive exactly as the lexer reads
    # them.
    comment_free = re.sub(r'#.*', '', text)
    referenced = set(re.findall(r'(?i)\b(?:image|bitmap)\s*"([^"]+)"', comment_free))
    for image in sorted(referenced):
        if image != background and (model_dir / image).exists():
            shutil.copyfile(model_dir / image, out_dir / image)
            manifest['files'].append(image)
    # Drawn keys carry no art file; their printed labels live in the stock
    # face. Crop each key's region at its original unscaled offset and size,
    # then resize to match the scaled key art so labels survive the re-flow.
    for button in ordered:
        if button['image']:
            continue
        size_match = re.search(r'\bsize\s+(\d+)\s+(\d+)',
                               button['head'] + ' ' + button['tail'])
        if not size_match:
            continue
        w, h = int(size_match.group(1)), int(size_match.group(2))
        x, y = button['old']
        x = min(x, face.width - 1)
        y = min(y, face.height - 1)
        cropped = face.crop((x, y, min(x + w, face.width), min(y + h, face.height)))
        number = re.search(r'button\s+(\S+)', button['head']).group(1)
        name = f'{model}-{variant}-key_{number}.png'
        cropped.resize((w * scale, h * scale), Image.LANCZOS).save(out_dir / name)
        if name not in manifest['files']:
            manifest['files'].append(name)
        button['image'] = name
    for button in ordered:
        if not button['image'] or not (model_dir / button['image']).is_file():
            continue  # cropped drawn keys were written to out_dir already
        with Image.open(model_dir / button['image']) as source:
            target_size = (source.width * scale, source.height * scale) if voyager or banks else (key_w, key_h)
            if source.size == target_size:
                shutil.copyfile(model_dir / button['image'], out_dir / button['image'])
                name = button['image']
            else:
                # Wide ENTER/0/PRINT artwork must fit its assigned cell even
                # when the overall scale is one (notably Topcat portrait).
                name = f'{model}-{variant}-{button["image"]}'
                source.convert('RGBA').resize(target_size, Image.LANCZOS).save(out_dir / name)
        if name not in manifest['files']:
            manifest['files'].append(name)
        button['image'] = name
    link_firmware(model_dir / f'{model}.ncd', out_dir / f'{model}.ncd')
    # The model's other firmware (prepare_models.FIRMWARE), beside its NCD.
    for ncd in sorted(model_dir.glob('*.ncd')):
        if ncd.name != f'{model}.ncd':
            link_firmware(ncd, out_dir / ncd.name)
            manifest['files'].append(ncd.name)

    switch_art = {}
    if switches and scale != 1:
        for block in re.findall(r'(?ms)^switch\s+\d+\s*\n(.*?)^end\s*$', text):
            for image in re.findall(r'\bimage\s+"([^"\n]+)"', block):
                if image in switch_art:
                    continue
                name = f'{model}-{variant}-switch-{image}'
                with Image.open(model_dir / image) as source:
                    source.resize((source.width*scale, source.height*scale), Image.LANCZOS).save(out_dir / name)
                switch_art[image] = name
                manifest['files'].append(name)

    out_lines = []
    in_display = False
    in_global = False
    in_switch = False
    replaced_display = False
    switch_index = 0
    for line in text.splitlines():
        if re.match(r'^switch\s+\d+\s*$', line.strip()):
            in_switch = True
        elif in_switch and re.match(r'^end\b', line.strip()):
            in_switch = False
        if in_switch:
            for original, scaled in switch_art.items():
                line = line.replace('"'+original+'"', '"'+scaled+'"')
        if re.match(r'(?i)^global\s*$', line.strip()):
            in_global = True
            out_lines.append(line)
            out_lines.append('  orientation "'+('horizontal' if orientation == 'landscape' else 'vertical')+'"')
            continue
        if in_global and re.match(r'(?i)^orientation\b', line.strip()):
            continue
        elif in_global and re.match(r'(?i)^end\b', line.strip()):
            in_global = False
        if re.match(r'^display\s*$', line.strip()):
            in_display = True
        elif in_display and not replaced_display and re.match(r'^\s*offset\s+\d+\s+\d+', line):
            out_lines.append(f'{line[:len(line) - len(line.lstrip())]}offset {display_x} {display_y}')
            replaced_display = True
            continue
        elif in_display and re.match(r'^end\b', line.strip()):
            in_display = False
        stripped = line.strip()
        if in_global and re.match(r'(?i)^image\s+"', stripped) and 'credit' not in stripped:
            # Only the global background is replaced; segment and annunciator
            # image lines keep their references and inline geometry.
            out_lines.append(f'{line[:len(line) - len(line.lstrip())]}image "{art_name}"')
            continue
        if in_global and re.match(r'(?i)^overlay\s+default\s+image', stripped):
            # The overlay is baked into the generated panel (display region
            # and key labels), so the variant does not reference it.
            continue
        image_match = BUTTON.match(line)
        plain_match = None if image_match else BUTTON_PLAIN.match(line)
        if image_match or plain_match:
            head = (re.sub(r'image\s+"[^"]+"\s*$', '', image_match.group(1))
                    if image_match else plain_match.group(1) + plain_match.group(2))
            for candidate in ordered:
                if candidate['head'] == head:
                    x, y = wells[ordered.index(candidate)]
                    art_token = (f'image "{candidate["image"]}"  '
                                 if candidate['image'] else '')
                    # Let the loader infer hitboxes from the final key art.
                    # Original explicit sizes would leave scaled plain keys
                    # only partly clickable.
                    head = re.sub(r'\bsize\s+\d+\s+\d+\s*', '', candidate['head'])
                    tail = re.sub(r'\bsize\s+\d+\s+\d+\s*', '', candidate['tail'])
                    out_lines.append(f'{head}{art_token}offset {x} {y}  {tail}')
                    break
            else:
                out_lines.append(line)
            continue
        if re.match(r'^\s*offset\s+\d+\s+\d+', line) and out_lines and \
                re.match(r'^switch\s+\d+\s*$', (out_lines[-1] or '').strip()) and \
                switch_index < len(switch_positions):
            x, y = switch_positions[switch_index]
            switch_index += 1
            out_lines.append(f'{line[:len(line) - len(line.lstrip())]}offset {x} {y}')
            continue
        out_lines.append(line)
    if switch_index != len(switches):
        raise ValueError(f'{model}: switch re-placement missed a switch block')
    if paper:
        out_lines.append(f'paper offset {margin} {margin} size {width-2*margin} {paper_band-18} end')
    if display_scale != 1:
        block = re.search(r'(?ms)^display\s*\n.*?^end[^\n]*', '\n'.join(out_lines))
        assert block is not None
        lines = block.group().splitlines()
        for i, line in enumerate(lines):
            if i <= 1 or 'image ' in line:
                continue  # global display offset, or segment-image source rectangle
            lines[i] = re.sub(r'\b(size|offset)\s+(\d+)\s+(\d+)',
                              lambda m: f'{m[1]} {int(m[2])*display_scale} {int(m[3])*display_scale}', line)
        output = '\n'.join(out_lines)
        out_lines = (output[:block.start()] + '\n'.join(lines) + output[block.end():]).splitlines()
    header = (f'# {model} {variant} layout: generated re-flow of the stock {model} skin\n'
              f'# for the opposite orientation. Key codes and display semantics are preserved; LCD and annunciator\n'
              f'# geometry scales together where enlarged; derived art from the GPL-2 original skin.\n')
    (out_dir / f'{model}.kml').write_text(header + '\n'.join(out_lines) + '\n')
    return manifest


def main():
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument('--model', type=Path, required=True, help='prepared model directory')
    parser.add_argument('--orientation', required=True, choices=('portrait', 'landscape'))
    parser.add_argument('--columns', type=int, default=None)
    parser.add_argument('--variant', default=None)
    parser.add_argument('--scale', type=int, default=None)
    args = parser.parse_args()
    info = generate(args.model, args.orientation, args.variant, args.columns, args.scale)
    print(f'{info["model"]}-{info["variant"]}: canvas {info["canvas"][0]}x{info["canvas"][1]}, '
          f'{info["rows"]} rows x {info["columns"]} columns, {info["keys"]} keys')


if __name__ == '__main__':
    main()
