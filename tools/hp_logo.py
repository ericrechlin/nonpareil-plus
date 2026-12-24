# SPDX-License-Identifier: GPL-2.0-or-later
"""Historic nameplate emblems from Eric Rechlin's SVGs (third_party/emblems)."""

import math
import re
from functools import lru_cache
from pathlib import Path
from xml.etree import ElementTree

from fontTools.pens.areaPen import AreaPen
from fontTools.pens.basePen import BasePen
from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.recordingPen import RecordingPen
from fontTools.pens.transformPen import TransformPen
from fontTools.svgLib.path import parse_path

SOURCES = Path(__file__).resolve().parents[1] / 'third_party/emblems'
# logo_round is the existing model number ink on the landscape badge.
COLOURS = {'logo_frame': '#cfcabb', 'logo_black': '#000000', 'logo_blue': '#0095d5', 'logo_round': '#efeadb'}
ASPECT = 2.0  # The existing nameplate frame, used to reserve space around the SVG.


def _read_closed_path(data, pen):
    """Read the emblem's closed contours with explicit SVG closing lines."""
    *contours, tail = re.split('[zZ]', data.strip())
    if tail:
        raise ValueError('expected closed emblem contours')
    start = (0, 0)
    contour = RecordingPen()
    for commands in contours:
        parse_path(commands, contour, current_pos=start)
        contour.value.pop()    # endPath: the SVG close command was split off above
        start = contour.value[0][1][0]
        # Preserve the original exact endpoint comparison in SVG coordinates.
        # Newer FontTools drops near-equal closing lines, shifting the emitted
        # face path commands (including their eight-command line breaks).
        if contour.value[-1][1][-1] != start:
            contour.lineTo(start)
        contour.closePath()
        contour.replay(pen)
        contour.value.clear()


class _Flatten(BasePen):
    """A path's closed contours as polygons, each curve cut into 32 straight pieces."""

    def __init__(self):
        super().__init__(None)
        self.polygons = []

    def _moveTo(self, p):
        self.polygons.append([p])

    def _lineTo(self, p):
        self.polygons[-1].append(p)

    def _curveToOne(self, a, b, c):
        (x0, y0), n = self._getCurrentPoint(), 32
        for i in range(1, n + 1):
            u = i / n
            v = 1 - u
            self.polygons[-1].append((v ** 3 * x0 + 3 * v * v * u * a[0] + 3 * v * u * u * b[0] + u ** 3 * c[0],
                                      v ** 3 * y0 + 3 * v * v * u * a[1] + 3 * v * u * u * b[1] + u ** 3 * c[1]))

    def _qCurveToOne(self, a, b):
        x0, y0 = self._getCurrentPoint()
        self._curveToOne((x0 + 2 * (a[0] - x0) / 3, y0 + 2 * (a[1] - y0) / 3),
                         (b[0] + 2 * (a[0] - b[0]) / 3, b[1] + 2 * (a[1] - b[1]) / 3), b)


def _stroke_outline(data, width, miter_limit, pen):
    """A stroked closed path (the card emblem draws its two fields as
    outlines) as filled outlines: one quadrilateral per straight piece of the flattened
    path and one wedge per corner on its outer side, mitred (bevelled past the SVG's
    miter limit), each wound as the emblems' filled outlines are, so that a nonzero
    fill (TrueType's, and the faces') paints their union, the stroke."""
    flat = _Flatten()
    parse_path(data, flat)
    d = width / 2

    def emit(points):
        area = AreaPen()
        _polygon(points, area)
        _polygon(points if area.value > 0 else points[::-1], pen)

    for poly in flat.polygons:
        points = []
        for p in poly:
            if not points or math.dist(p, points[-1]) > 1e-6:
                points.append(p)
        if len(points) > 1 and math.dist(points[0], points[-1]) <= 1e-6:
            points.pop()
        n = len(points)
        if n < 2:
            continue
        normals = []
        for i in range(n):
            (x0, y0), (x1, y1) = points[i], points[(i + 1) % n]
            length = math.hypot(x1 - x0, y1 - y0)
            normals.append(((y1 - y0) / length, (x0 - x1) / length))
        for i in range(n):
            (x0, y0), (x1, y1), (nx, ny) = points[i], points[(i + 1) % n], normals[i]
            emit([(x0 + nx * d, y0 + ny * d), (x1 + nx * d, y1 + ny * d),
                  (x1 - nx * d, y1 - ny * d), (x0 - nx * d, y0 - ny * d)])
        for i in range(n):
            (px, py), a, b = points[(i + 1) % n], normals[i], normals[(i + 1) % n]
            turn = a[0] * b[1] - a[1] * b[0]
            if abs(turn) < 1e-9:
                continue
            side = 1 if turn > 0 else -1        # the corner's outer side
            a, b = (side * a[0], side * a[1]), (side * b[0], side * b[1])
            ea, eb = (px + a[0] * d, py + a[1] * d), (px + b[0] * d, py + b[1] * d)
            dot = a[0] * b[0] + a[1] * b[1]
            if 1 + dot > 1e-9 and 2 / math.sqrt(2 + 2 * dot) <= miter_limit:
                k = d / (1 + dot)
                emit([(px, py), ea, (px + (a[0] + b[0]) * k, py + (a[1] + b[1]) * k), eb])
            else:
                emit([(px, py), ea, eb])


def _polygon(points, pen):
    pen.moveTo(points[0])
    for p in points[1:]:
        pen.lineTo(p)
    pen.closePath()


def _style(element):
    return dict(part.split(':', 1) for part in (element.get('style') or '').split(';') if ':' in part)


@lru_cache(maxsize=None)
def artwork(series):
    """Read the supplied path outlines with the SVG's nested group transforms."""
    paths = []
    bounds = BoundsPen(None)

    def read(element, pen):
        if matrix := element.get('transform'):
            transform = tuple(map(float, matrix.removeprefix('matrix(').removesuffix(')').split(',')))
            pen = TransformPen(pen, transform)
        if element.tag.endswith('}path'):
            style = _style(element)
            if style.get('fill') == 'none' and float(style.get('stroke-width', 0)) > 0:
                _stroke_outline(element.attrib['d'], float(style['stroke-width']),
                                float(style.get('stroke-miterlimit', 4)), pen)
            else:
                _read_closed_path(element.attrib['d'], pen)
            recording.replay(bounds)
            paths.append(tuple(recording.value))
            recording.value.clear()
        for child in element:
            read(child, pen)

    recording = RecordingPen()
    read(ElementTree.parse(SOURCES / f'hp-emblem-{series}.svg').getroot(), recording)
    return paths, bounds.bounds


def draw_paths(add, series, cx, cy, w, h, inks, anchor=None):
    """Fit the actual ink bounds inside the box, with one scale for both axes."""
    paths, (x0, y0, x1, y1) = artwork(series)
    scale = min(w / (x1 - x0), h / (y1 - y0))
    mx, my = (x0 + x1) / 2, (y0 + y1) / 2
    uniform = f' uniform {anchor[0]:.2f} {anchor[1]:.2f}' if anchor else ''
    commands = {'moveTo': 'M', 'lineTo': 'L', 'curveTo': 'C'}

    for path, ink in zip(paths, inks, strict=True):
        # Face fills close each contour implicitly and use the SVG's nonzero winding.
        vertices = [
            commands[op] + ' ' + ' '.join(
                f'{cx + (x - mx) * scale:.2f} {cy + (y - my) * scale:.2f}' for x, y in points)
            for op, points in path if op != 'closePath'
        ]
        # A cubic is seven tokens. Eight commands fit even with the uniform anchor.
        for offset in range(0, len(vertices), 8):
            head = f'path {ink}{uniform}' if offset == 0 else 'path+'
            add(head + ' ' + ' '.join(vertices[offset:offset + 8]))


def aspect(series):
    _, (x0, y0, x1, y1) = artwork(series)
    return (x1 - x0) / (y1 - y0)


def rim_width(h):
    return max(0.8, h * 0.06)


def draw(f, x, cy, h, *, series='classic', anchor=None, uniform=True, keep_width=False):
    """Fit an even frame around the emblem, retaining its height or width."""
    rim = rim_width(h)
    cx = x + ASPECT * h / 2
    if keep_width:
        w = ASPECT * h
        h = (w - 2 * rim) / aspect(series) + 2 * rim
    else:
        w = (h - 2 * rim) * aspect(series) + 2 * rim
    draw_frame(f, cx, cy, w, h, rim, series=series, anchor=anchor, uniform=uniform)


def draw_frame(f, cx, cy, w, h, rim, *, series='classic', anchor=None, uniform=True):
    """Draw the mark and its backing with the given outer dimensions and rim."""
    if uniform and anchor is None:
        anchor = (cx, cy)
    options = [f'uniform {anchor[0]:.2f} {anchor[1]:.2f}'] if anchor else []
    radius = ('radius 1',) if rim else ()    # a zero radius is the default, and is left out
    f.rect(cx - w / 2, cy - h / 2, w, h, *radius, 'fill logo_frame', *options)
    # The attachments list the right field, left field, h, then p.
    right = 'logo_blue' if series == 'classic' else 'logo_black'
    draw_paths(f.add, series, cx, cy, w - 2 * rim, h - 2 * rim,
               (right, 'logo_black', 'logo_black', 'logo_black'), anchor)


def draw_mono(add, cx, cy, w, h, ink, anchor):
    """Draw the 1979–2010 emblem in the model's metallic ink."""
    draw_paths(add, 'voyager', cx, cy, w, h, (ink,) * 4, anchor)


# The 1979 HP mark with HEWLETT PACKARD beside it, the artwork for the Pioneers' faces
# (Emu42+, Emu71+): the logo block and the two-row wordmark, as the HP-75C's nameplate prints it.
WORDMARK_1979 = SOURCES / 'hp-logo-1979-wordmark.svg'


def _svg_transform(element, transform):
    value = element.get('transform')
    if not value:
        return transform
    name, args = value.split('(', 1)
    args = [float(arg) for arg in args.rstrip(')').replace(',', ' ').split()]
    if name == 'matrix':
        return transform.transform(args)
    if name == 'translate':
        return transform.translate(*(args + [0])[:2])
    raise ValueError(f'{WORDMARK_1979.name}: unsupported transform {value}')


@lru_cache(maxsize=None)
def wordmark_1979():
    """The SVG's filled shapes (paths and polygons, each a list of contours of face commands)
    and their bounds."""
    from fontTools.misc.transform import Identity

    shapes, bounds = [], BoundsPen(None)

    def read(element, transform):
        transform = _svg_transform(element, transform)
        tag = element.tag.rsplit('}', 1)[-1]
        recording = RecordingPen()
        if tag == 'path':
            parse_path(element.attrib['d'], TransformPen(recording, transform))
        elif tag == 'polygon':
            values = iter(map(float, element.attrib['points'].replace(',', ' ').split()))
            points = [transform.transformPoint(point) for point in zip(values, values)]
            recording.moveTo(points[0])
            for point in points[1:]:
                recording.lineTo(point)
            recording.closePath()
        if recording.value:
            recording.replay(bounds)
            shapes.append(tuple(recording.value))
        for child in element:
            read(child, transform)

    read(ElementTree.parse(WORDMARK_1979).getroot(), Identity)
    return shapes, bounds.bounds


def wordmark_1979_aspect():
    _, (x0, y0, x1, y1) = wordmark_1979()
    return (x1 - x0) / (y1 - y0)


def draw_wordmark_1979(add, x, y, h, ink, anchor=None, dx=0, dy=0):
    """The 1979 mark and wordmark in INK, its ink box's top left at X, Y and H tall, moved by
    DX, DY (for a highlight under it). Returns its width."""
    shapes, (x0, y0, x1, y1) = wordmark_1979()
    scale = h / (y1 - y0)
    uniform = f' uniform {anchor[0]:.2f} {anchor[1]:.2f}' if anchor else ''
    commands = {'moveTo': 'M', 'lineTo': 'L', 'curveTo': 'C', 'qCurveTo': 'Q'}
    for shape in shapes:
        vertices = []
        here = None
        for op, points in shape:
            if op in ('closePath', 'endPath'):
                continue
            if op == 'qCurveTo' and len(points) != 2:
                raise ValueError('expected one control point per quadratic')
            text = [f'{x + dx + (px - x0) * scale:.2f} {y + dy + (py - y0) * scale:.2f}' for px, py in points]
            # A line to where the contour already is draws nothing. fontTools before 4.6x writes
            # one as an SVG path closes and later versions don't, so it is left out: the face is
            # the same whichever fontTools generates it.
            if op == 'lineTo' and text[-1] == here:
                continue
            vertices.append(commands[op] + ' ' + ' '.join(text))
            here = text[-1]
        # Face fills close each contour implicitly; eight commands to a line, as draw_paths.
        for offset in range(0, len(vertices), 8):
            head = f'path {ink}{uniform}' if offset == 0 else 'path+'
            add(head + ' ' + ' '.join(vertices[offset:offset + 8]))
    return (x1 - x0) * scale
