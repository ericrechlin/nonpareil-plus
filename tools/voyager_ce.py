# SPDX-License-Identifier: GPL-2.0-or-later
"""Collector's Edition lettering and its position in badge coordinates."""
import gzip
from functools import lru_cache
from pathlib import Path
import xml.etree.ElementTree as ET

from fontTools.misc.transform import Identity
from fontTools.pens.recordingPen import RecordingPen
from fontTools.pens.transformPen import TransformPen
from fontTools.svgLib.path import parse_path

from hp_logo import _svg_transform

VARIANTS = {"15c": ("HP 15c CE", "15c-192"), "16c": ("HP 16c CE", "16c-extended")}
ART = Path(__file__).resolve().parents[1] / "pacs/adaptive/voyager-ce-wordmark.svg.gz"
# Centerline bounds of the badge box in the supplied SVG's viewBox.
BADGE = (69.812343588, 5.872439553, 105.012342708, 40.913372010)


@lru_cache
def paths():
    root = ET.fromstring(gzip.decompress(ART.read_bytes()))
    result = []

    def visit(node, transform):
        transform = _svg_transform(node, transform)
        if "d" in node.attrib:
            pen = RecordingPen()
            parse_path(node.attrib["d"], TransformPen(pen, transform))
            result.append(pen.value)
        for child in node:
            visit(child, transform)

    visit(root, Identity)
    return result


def transform_for(badge):
    left, top, right, bottom = badge
    x0, y0, x1, y1 = BADGE
    sx, sy = (right - left) / (x1 - x0), (bottom - top) / (y1 - y0)
    return Identity.translate(left, top).scale(sx, sy).translate(-x0, -y0)


def face_paths(badge):
    transform = transform_for(badge)
    opcodes = {"moveTo": "M", "lineTo": "L", "curveTo": "C", "qCurveTo": "Q"}
    for glyph in paths():
        commands = []
        for op, points in glyph:
            if op in opcodes:
                coords = " ".join(f"{x:.5f} {y:.5f}" for x, y in
                                  map(transform.transformPoint, points))
                commands.append(f"{opcodes[op]} {coords}")
        for offset in range(0, len(commands), 8):
            start = "path #000000" if offset == 0 else "path+"
            yield f"{start} " + " ".join(commands[offset:offset + 8])
