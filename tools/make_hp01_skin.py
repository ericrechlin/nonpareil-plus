#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate the HP-01 skin (KML + PNG assets) for the cricket core.

All artwork is drawn here from scratch: it is generated art, not a
photograph, and uses no third-party images (the panamatik photo skins are
not licensed for reuse). Layout, colours and every printed legend follow
the keyboard figure in HP's *HP-01 Owner's Guide* (00001-90001, Rev. C,
May 1977), "HP-01 Highlights", printed page 7 (PDF page 9), and the
"HP-01 Keyboard Summary" on pages 8-9:

* black display window with red LED digits and HEWLETT - PACKARD below;
* dark slate keyboard field with black round keys and white legends;
* gold legends on S, D, A, M, T and the gold shift key (a triangle);
* rings around the recessed R and S keys;
* gold shift legends printed above the : + - x / = p row:
  DW, 21, -/+, exchange arrows, T>, >T and a.

Text uses Pillow's bundled Aileron font (ImageFont.load_default) so the
output is byte-reproducible without system fonts; symbols (x, divide,
minus, triangle, arrows) are drawn as shapes. tests/test_hp01_assets.py
checks that this script reproduces nui/01 exactly.

Output: 01.kml, hp01-background.png, hp01-segments.png, key_<code>.png
"""
import argparse
import os

from PIL import Image, ImageDraw, ImageFont

# Display: 9 cells of 40x64 px. A cell shows a digit, a minus, a point or a
# colon (proc_cricket.c cricket_display_scan), never a digit and a point.
CELL_W, CELL_H = 40, 64
DISP_X, DISP_Y = 53, 26          # first cell, top of the digit area
SEG_SS = 8                       # segment chart: SEG_SS x the cell, area-averaged

# Keys: 4 rows x 7 columns of round keys.
KEY_D = 46
KEY_GAP_X = 12
ROW_GAPS = [14, 26, 14]          # extra room above row 3 for shift legends
KEYS_X0 = 36
KEYS_Y0 = 158

W = KEYS_X0 * 2 + 7 * KEY_D + 6 * KEY_GAP_X
H = KEYS_Y0 + 4 * KEY_D + sum(ROW_GAPS) + 34

# Owner's Guide figure palette (approximate, from the colour scan).
CASE = (176, 180, 186)
# Outside the rounded case. tools/layouts.py takes the portrait panel colour
# from pixel (2, 2) + 12, so this makes the portrait panel the keyboard-field
# colour and the shift legends it carries over blend in.
OUTSIDE = (21, 9, 11)      # FIELD - 12
CASE_EDGE = (120, 124, 130)
CASE_LIGHT = (214, 217, 222)
BEZEL = (36, 38, 42)
WINDOW = (12, 10, 10)
# The keyboard plate: near black, as on the real watch (0.16;
# the MoHPC photograph https://i.redd.it/07dcd628m9sa1.jpg, SHA-256
# 9d50af36...23ad, plate between the keys #211517), edged in the window's black.
FIELD = (33, 21, 23)
FIELD_EDGE = (12, 10, 10)
KEY = (26, 27, 30)
KEY_RIM = (70, 73, 80)
RING = (128, 132, 140)
KEY_HILITE = (58, 60, 66)
WHITE = (236, 236, 236)
GOLD = (232, 168, 40)
BRAND = (200, 202, 206)
LED_BG = (16, 10, 10)
LED_ON = (255, 54, 36)

# Production keyboard (Owner's Guide figure and keyboard summary):
# (legend, code, gold legend?, shift legend above the key or None).
ROWS = [
    [("R", 62, False, None), ("0", 15, False, None), ("1", 14, False, None),
     ("2", 12, False, None), ("3", 11, False, None), ("4", 9, False, None),
     ("S", 60, True, None)],
    [(".", 54, False, None), ("5", 7, False, None), ("6", 6, False, None),
     ("7", 4, False, None), ("8", 3, False, None), ("9", 1, False, None),
     ("C", 57, False, None)],
    [(":", 55, False, "DW"), ("+", 31, False, "21"), ("-", 30, False, "-/+"),
     ("x", 28, False, "xchg"), ("div", 27, False, "T>"), ("=", 25, False, ">T"),
     ("p", 59, False, "a")],
    [("D", 52, True, None), ("/", 39, False, None), ("A", 38, True, None),
     ("shift", 36, True, None), ("M", 35, True, None), ("%", 33, False, None),
     ("T", 51, True, None)],
]
RINGED = {62, 60}                # recessed R and S keys
RING_PAD = 4                     # their ring is part of the key art and box

# Host-key scancodes for each calculator key (KML "map" targets)
SCANCAN = {
    62: "r", 15: "0", 14: "1", 12: "2", 11: "3", 9: "4", 60: "s",
    54: "period", 7: "5", 6: "6", 4: "7", 3: "8", 1: "9", 57: "c",
    55: "semicolon", 31: "plus", 30: "minus", 28: "asterisk", 27: "slash",
    25: "equal", 59: "p",
    52: "d", 39: "question", 38: "a", 36: "asciicircum", 35: "m",
    33: "percent", 51: "t",
}

# Segment chart colors: each segment drawn in its own unique RGB; the KML
# declares the same colors so pixels map to segment bits. No two segments
# share a pixel, so an unlit segment never cuts into a lit one.
SEG_COLORS = {
    "a": (255, 0, 0),      # top bar          -> bit 0
    "b": (0, 255, 0),      # upper right      -> bit 1
    "c": (0, 0, 255),      # lower right      -> bit 2
    "d": (255, 255, 0),    # bottom bar       -> bit 3
    "e": (255, 0, 255),    # lower left       -> bit 4
    "f": (0, 255, 255),    # upper left       -> bit 5
    "g": (255, 128, 0),    # middle bar       -> bit 6
    "o": (255, 0, 128),    # colon lower dot (the point) -> bit 14
    "q": (128, 128, 255),  # colon upper dot  -> bit 16
}


def font(size):
    return ImageFont.load_default(size=size)


def key_origin(row, col):
    x = KEYS_X0 + col * (KEY_D + KEY_GAP_X)
    y = KEYS_Y0 + row * KEY_D + sum(ROW_GAPS[:row])
    return x, y


def text_center(d, cx, cy, text, size, fill):
    d.text((cx, cy), text, font=font(size), fill=fill, anchor="mm")


def draw_symbol(d, name, cx, cy, fill, s=1.0):
    """Key symbols drawn as shapes (no font glyph dependency)."""
    if name == "x":
        r = 6 * s
        d.line([cx - r, cy - r, cx + r, cy + r], fill=fill, width=3)
        d.line([cx - r, cy + r, cx + r, cy - r], fill=fill, width=3)
    elif name == "div":
        d.rectangle([cx - 7, cy - 1, cx + 7, cy + 1], fill=fill)
        d.ellipse([cx - 2, cy - 7, cx + 2, cy - 3], fill=fill)
        d.ellipse([cx - 2, cy + 3, cx + 2, cy + 7], fill=fill)
    elif name == "-":
        d.rectangle([cx - 7, cy - 1, cx + 7, cy + 1], fill=fill)
    elif name == "+":
        d.rectangle([cx - 7, cy - 1, cx + 7, cy + 1], fill=fill)
        d.rectangle([cx - 1, cy - 7, cx + 1, cy + 7], fill=fill)
    elif name == "=":
        d.rectangle([cx - 7, cy - 4, cx + 7, cy - 2], fill=fill)
        d.rectangle([cx - 7, cy + 2, cx + 7, cy + 4], fill=fill)
    elif name == "shift":
        d.polygon([(cx, cy - 7), (cx + 8, cy + 6), (cx - 8, cy + 6)], fill=fill)
    elif name == ".":
        d.ellipse([cx - 3, cy + 2, cx + 3, cy + 8], fill=fill)
    elif name == ":":
        d.ellipse([cx - 3, cy - 8, cx + 3, cy - 2], fill=fill)
        d.ellipse([cx - 3, cy + 2, cx + 3, cy + 8], fill=fill)
    else:
        text_center(d, cx, cy + 1, name, 21, fill)


def draw_key(d, x, y, label, gold, ringed, offset=0):
    if ringed:
        d.ellipse([x - 4 + offset, y - 4 + offset, x + KEY_D + 3 + offset,
                   y + KEY_D + 3 + offset], outline=RING, width=2)
    d.ellipse([x + offset, y + offset, x + KEY_D - 1 + offset, y + KEY_D - 1 + offset],
              fill=KEY, outline=KEY_RIM, width=2)
    d.arc([x + 5 + offset, y + 4 + offset, x + KEY_D - 6 + offset, y + KEY_D - 8 + offset],
          200, 320, fill=KEY_HILITE, width=2)
    draw_symbol(d, label, x + KEY_D // 2 + offset, y + KEY_D // 2 + offset,
                GOLD if gold else WHITE)


def draw_shift_legend(d, legend, cx, base):
    """Gold shift legend centred above a key, its baseline at `base`."""
    y = base - 6
    if legend == "xchg":                     # exchange: two opposite arrows
        d.line([cx - 9, y - 3, cx + 9, y - 3], fill=GOLD, width=2)
        d.polygon([(cx + 10, y - 3), (cx + 5, y - 7), (cx + 5, y + 1)], fill=GOLD)
        d.line([cx - 9, y + 3, cx + 9, y + 3], fill=GOLD, width=2)
        d.polygon([(cx - 10, y + 3), (cx - 5, y - 1), (cx - 5, y + 7)], fill=GOLD)
    elif legend in ("T>", ">T"):             # decimal-hour conversions
        tri_left = legend == ">T"
        t_x = cx + (4 if tri_left else -4)
        text_center(d, t_x, y, "T", 14, GOLD)
        tx = cx - 9 if tri_left else cx + 6
        d.polygon([(tx, y - 4), (tx + 5, y), (tx, y + 4)], fill=GOLD)
    elif legend == "-/+":
        d.rectangle([cx - 13, y - 1, cx - 7, y], fill=GOLD)
        text_center(d, cx, y, "/", 14, GOLD)
        d.rectangle([cx + 6, y - 1, cx + 13, y], fill=GOLD)
        d.rectangle([cx + 9, y - 4, cx + 10, y + 3], fill=GOLD)
    else:
        text_center(d, cx, y, legend, 14, GOLD)


def make_background(path):
    img = Image.new("RGB", (W, H), OUTSIDE)
    d = ImageDraw.Draw(img)
    # Steel case with a lighter inner edge, as in the figure.
    d.rounded_rectangle([1, 1, W - 2, H - 2], radius=34, fill=CASE, outline=CASE_EDGE, width=3)
    d.rounded_rectangle([7, 7, W - 8, H - 8], radius=30, outline=CASE_LIGHT, width=2)
    # Dark face: display window above the keyboard field.
    d.rounded_rectangle([14, 14, W - 15, H - 15], radius=26, fill=BEZEL)
    # The crystal's corners are rounded only at the top: it meets the keyboard
    # plate in a straight edge (0.16).
    d.rounded_rectangle([22, 20, W - 23, KEYS_Y0 - 32], radius=18, fill=WINDOW,
                        corners=(True, True, False, False))
    d.rectangle([DISP_X - 6, DISP_Y - 4, DISP_X + 9 * CELL_W + 5, DISP_Y + CELL_H + 4],
                fill=LED_BG)
    # Wordmark below the digits, letter-spaced as printed.
    brand = "HEWLETT  •  PACKARD"
    f = font(15)
    spacing = 6
    widths = [d.textlength(ch, font=f) for ch in brand]
    total = sum(widths) + spacing * (len(brand) - 1)
    x = (W - total) / 2
    for ch, w in zip(brand, widths):
        if ch == "•":
            # The original ellipse spans five pixels, including its endpoints.
            # Supersample the 7.5 px dot around the same centre.
            samples, tile = 8, 11
            mask = Image.new("L", (tile * samples, tile * samples))
            centre, radius = tile * samples / 2, 3.75 * samples
            ImageDraw.Draw(mask).ellipse((centre - radius, centre - radius, centre + radius - 1,
                                          centre + radius - 1), fill=255)
            mask = mask.resize((tile, tile), Image.Resampling.BOX)
            dot_x, dot_y = int(x + w / 2), KEYS_Y0 - 44
            img.paste(BRAND, (dot_x - tile // 2, dot_y - tile // 2,
                              dot_x + tile // 2 + 1, dot_y + tile // 2 + 1), mask)
        else:
            d.text((x, KEYS_Y0 - 44), ch, font=f, fill=BRAND, anchor="lm")
        x += w + spacing
    # Keyboard field.
    d.rounded_rectangle([22, KEYS_Y0 - 28, W - 23, H - 21], radius=18,
                        fill=FIELD, outline=FIELD_EDGE, width=2, corners=(False, False, True, True))
    for r, row in enumerate(ROWS):
        for c, (label, code, gold, shift) in enumerate(row):
            x, y = key_origin(r, c)
            draw_key(d, x, y, label, gold, code in RINGED)
            if shift:
                draw_shift_legend(d, shift, x + KEY_D // 2, y - 3)
    img.save(path, optimize=True)


def make_key_images(outdir):
    """Key art identical to the key drawn on the background. The native
    renderer darkens a pressed key's box itself; tools/layouts.py composites
    these images to cut each key for the generated portrait layout."""
    for r, row in enumerate(ROWS):
        for c, (label, code, gold, shift) in enumerate(row):
            pad = RING_PAD if code in RINGED else 0
            size = KEY_D + 2 * pad
            img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
            draw_key(ImageDraw.Draw(img), 0, 0, label, gold, bool(pad), offset=pad)
            img.save(os.path.join(outdir, f"key_{code}.png"), optimize=True)


def make_segments(path):
    """The LED digit chart for one 40x64 cell, drawn SEG_SS times larger; the
    renderer area-averages it down to the cell (segment_coverage.c), so the
    digits are antialiased. The shapes are
    tools/hp01_led.py's, the adaptive face's too: thin slanted strokes from the
    photograph of a lit HP-01 (0.16), the digit 1/1.40 of the cell
    pitch high as there, and the colon's two dots, the lower one the point.
   Segments never overlap."""
    import hp01_led
    ss = SEG_SS
    img = Image.new("RGB", (CELL_W * ss, CELL_H * ss), (0, 0, 0))
    d = ImageDraw.Draw(img)
    for k, poly in hp01_led.placed(CELL_W / hp01_led.PITCH, CELL_W, CELL_H).items():
        d.polygon([(x * ss, y * ss) for x, y in poly], fill=SEG_COLORS[k])
    img.save(path, optimize=True)


def make_kml(path):
    seg_lines = "\n".join(
        f"\t\tsegment '{ch}' color {r} {g} {b}  end"
        for ch, (r, g, b) in SEG_COLORS.items())
    buttons = []
    scans = []
    for r, row in enumerate(ROWS):
        for c, (label, code, gold, shift) in enumerate(row):
            x, y = key_origin(r, c)
            pad = RING_PAD if code in RINGED else 0
            buttons.append(
                f'button {code}  image "key_{code}.png"  offset {x - pad} {y - pad}  end')
            scan = SCANCAN.get(code)
            if scan:
                scans.append(f'\tscancode "{scan}"  map 0 {code} end')
    kml = f"""# HP-01 skin for the Nonpareil native port.
# Generated art (tools/make_hp01_skin.py), not a photograph. Layout, colours
# and legends follow the keyboard figure in the HP-01 Owner's Guide
# (00001-90001 Rev. C, May 1977, p. 7) and its Keyboard Summary (pp. 8-9).

global
\ttitle "01 Calculator Watch"
\tauthor "Nonpareil native port"
\tmodel "01"
\timage "hp01-background.png"
\tcolor 0 {OUTSIDE[0]} {OUTSIDE[1]} {OUTSIDE[2]}
end

display
\toffset {DISP_X} {DISP_Y}
\tsize {9 * CELL_W} {CELL_H}

\tcolor 0 {LED_BG[0]} {LED_BG[1]} {LED_BG[2]}
\tcolor 1 {LED_BG[0]} {LED_BG[1]} {LED_BG[2]}
\tcolor 2 {LED_ON[0]} {LED_ON[1]} {LED_ON[2]}

\tdigits 9
\t\tsize {CELL_W} {CELL_H}
\t\toffset 0 0
\tend

\tsegments
\t\timage "hp01-segments.png" offset 0 0 size {CELL_W * SEG_SS} {CELL_H * SEG_SS}
{seg_lines}
\tend
end

{chr(10).join(scans)}

{chr(10).join(buttons)}
"""
    open(path, "w", encoding="utf-8").write(kml)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--output", required=True)
    args = ap.parse_args()
    os.makedirs(args.output, exist_ok=True)
    make_background(os.path.join(args.output, "hp01-background.png"))
    make_key_images(args.output)
    make_segments(os.path.join(args.output, "hp01-segments.png"))
    make_kml(os.path.join(args.output, "01.kml"))
    print(f"skin written to {args.output} ({W}x{H})")


if __name__ == "__main__":
    main()
