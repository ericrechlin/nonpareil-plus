# SPDX-License-Identifier: GPL-2.0-or-later
"""Encode the shared renderer's generated rear-label geometry per model."""
from collections import defaultdict
import re
import struct


def read_back_art(source):
    """Read the integer geometry and the exact bounds compiled into Nonpareil+."""
    text = source.read_text()
    definitions = {}
    for name, suffix, body in re.findall(r'\b(art_\w+)_(colours|shapes|ops|xy)\[\] = \{(.*?)\};', text, re.S):
        definitions[name, suffix] = tuple(int(n, 0) for n in re.findall(r'0x[0-9a-f]+|-?\d+', body))
    art = {}
    entries = re.findall(
        r'\{"([^"]+)", ([\d.]+), ([\d.]+), ([\d.]+), ([\d.]+), ([\d.]+), ([\d.]+), (\d+),\s+(art_\w+)_colours,',
        text)
    for name, w, h, x0, y0, x1, y1, count, key in entries:
        colours, rows, ops, xy = (definitions[key, suffix] for suffix in ("colours", "shapes", "ops", "xy"))
        shapes = []
        op_start = xy_start = 0
        for colour, rule, op_end, xy_end in zip(rows[::4], rows[1::4], rows[2::4], rows[3::4]):
            shapes.append((colour, rule, bytes(ops[op_start:op_end]), xy[xy_start:xy_end]))
            op_start, xy_start = op_end, xy_end
        if len(shapes) != int(count) or op_start != len(ops) or xy_start != len(xy):
            raise ValueError(f"Invalid rear-label geometry for {name}")
        art[name] = (tuple(map(float, (w, h, x0, y0, x1, y1))), colours, shapes)
    return art


def unsigned(value):
    if value < 0:
        raise ValueError("Expected unsigned value")
    out = bytearray()
    while value >= 128:
        out.append(128 | (value & 127))
        value >>= 7
    out.append(value)
    return out


def signed(value):
    return unsigned(2 * value if value >= 0 else -2 * value - 1)


def packed_bits(values, width):
    out = bytearray()
    accumulator = shift = 0
    for value in values:
        accumulator |= value << shift
        shift += width
        if shift >= 8:
            out.append(accumulator & 255)
            accumulator >>= 8
            shift -= 8
    if shift:
        out.append(accumulator)
    return out


def differences(predicted, actual, limit):
    """A translated copy whose rounded vertices differ by only a few units."""
    delta = [b - a for a, b in zip(predicted, actual, strict=True)]
    axes = [delta[axis::2] for axis in (0, 1)]
    low = [min(axis) for axis in axes]
    width = [(max(axis) - base).bit_length() for axis, base in zip(axes, low)]
    if max(width) > limit:
        return None
    return low, width, [[n - base for n in axis] for axis, base in zip(axes, low)]


def relative(xy):
    return [n - xy[i % 2] for i, n in enumerate(xy)]


def pack_view(view, landscape=None):
    """Share commands and coordinates, then record the lossless rounding corrections."""
    bounds, colours, shapes = view
    # Separate streams keep placements, opcodes, integer deltas and rounding
    # corrections adjacent to their own kind in the ordinary gzip stream.
    rows, placements, commands, coordinates, corrections = (bytearray() for _ in range(5))
    previous_origin = (0, 0)
    templates = defaultdict(list)
    if landscape is not None:
        for index, (_, _, ops, xy) in enumerate(landscape):
            templates[ops].append((index, relative(xy)))
    used = set()
    for index, (colour, evenodd, ops, xy) in enumerate(shapes):
        local = relative(xy)
        best = None
        for ref, original in templates[ops]:
            if not original or (landscape is not None and ref in used):
                continue
            # Most candidates already match with a translation. Try a fixed
            # point scale as well for the same symbols printed at other sizes.
            scales = [(4096, 4096)]
            if landscape is None and len(local) > 20:
                extent = lambda points, axis: max(points[axis::2]) - min(points[axis::2])
                scale = tuple(round(extent(local, a) * 4096 / extent(original, a))
                              if extent(original, a) else 4096 for a in (0, 1))
                if scale != scales[0] and all(1800 < k < 10000 for k in scale):
                    scales.append(scale)
            for sx, sy in scales:
                scaled = (sx, sy) != (4096, 4096)
                predicted = [(n * (sx, sy)[i % 2] + 2048) // 4096 for i, n in enumerate(original)] if scaled else original
                patch = differences(predicted, local, 1 if landscape is not None else 2)
                if patch is not None:
                    score = sum(patch[1]) * len(local) // 16 + (4 if scaled else 0)
                    if best is None or score < best[0]:
                        best = (score, ref, (sx, sy), patch)
                    if not score:
                        break
            if best and best[0] == 0:
                break
        if best and (landscape is not None or best[0] + 4 < len(ops) // 4 + len(xy) - 2):
            _, ref, scale, (low, widths, patch) = best
            used.add(ref)
            tag = (ref + 1) * 2 + (scale != (4096, 4096))
            rows += unsigned(tag)
            # Layouts may index their ink palettes differently, so keep the
            # paint and fill rule from this layout, independently of geometry.
            rows.append(colour * 2 + evenodd)
            rows.append(widths[0] | (widths[1] << 2))
            if scale != (4096, 4096):
                placements += signed(scale[0] - 4096) + signed(scale[1] - 4096)
            origin = tuple(xy[a] + low[a] for a in (0, 1))
            for axis in (0, 1):
                corrections += packed_bits(patch[axis], widths[axis])
        else:
            rows += unsigned(0)
            rows.append(colour * 2 + evenodd)
            rows += unsigned(len(ops))
            commands += packed_bits(ops, 2)
            previous = [0, 0]
            for i in range(2, len(local)):
                axis = i % 2
                coordinates += signed(local[i] - previous[axis])
                previous[axis] = local[i]
            origin = xy[:2]
        for axis in (0, 1):
            placements += signed(origin[axis] - previous_origin[axis])
        previous_origin = origin
        if landscape is None:
            templates[ops].append((index, local))
    lengths = (len(shapes), sum(len(s[2]) for s in shapes), sum(len(s[3]) for s in shapes))
    streams = (rows, placements, commands, coordinates, corrections)
    return (struct.pack("<6d", *bounds) + unsigned(len(colours)) + struct.pack(f"<{len(colours)}I", *colours)
            + b"".join(unsigned(n) for n in (*lengths, *(len(stream) for stream in streams)))
            + b"".join(streams))


def pack_back(model, art):
    landscape = art[model]
    portrait = art.get(model + "-portrait")
    return b"NPB1" + bytes([1 + bool(portrait)]) + pack_view(landscape) + (
        pack_view(portrait, landscape[2]) if portrait else b"")
