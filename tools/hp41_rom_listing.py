#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-41 program bytes as the real ROM lists them.

Wraps tests/hp41_listing.c (np-hp41-listing): a RAW program is imported into an
emulated 41CV and stepped in PRGM mode; the text the calculator shows for each
step is the listing. Everything here is the ROM's own reading of the bytes.
"""
import re
import subprocess
import tempfile
from pathlib import Path

END = bytes([0xC0, 0x00, 0x0D])
HEAD = bytes([0xC0, 0x00, 0xF2, 0x00, ord("T")])        # LBL "T"


def list_raw(tool, kml, code, steps, label="T", modules=(), size=None):
    """Return the display line for each step of RAW `code` (which begins LBL "T"); code=None lists
    the ROM program `label` of a plugged module instead."""
    with tempfile.TemporaryDirectory() as d:
        p = Path(d) / "p.raw"
        if code is None:                      # a module's own program: nothing to import
            p = "-"
        else:
            p.write_bytes(code)
        out = subprocess.run([tool, kml, str(p), label, str(steps), *([f"size={size}"] if size else []), *map(str, modules)],
                             capture_output=True, text=True, check=True).stdout
    return [l.rstrip() for l in out.splitlines() if not l.startswith("warning:")]


def clean(line):
    """Drop the step number (two or three digits); keep the shown text ('?' stays:
    the 41's alpha marker and every glyph outside ASCII)."""
    return re.sub(r"^\d+ ", "", line)
