#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check that a compiled RAW program reads back as its mnemonic listing.

The RAW file is imported into an emulated 41CV and stepped in PRGM mode
(tests/hp41_listing.c); the text the real ROM shows for each step must equal
the listing line (the ROM's display form: '?' for the quote mark and any
glyph outside ASCII, step number dropped, truncated to the 12-character
display). The compile is therefore checked by the ROM's own byte decoding,
not by the compiler's tables.

usage: hp41_raw_check.py <np-hp41-listing> <41cv.kml> <listing.txt> <program.raw> [module.mod ...]
Exit status 0 when every line matches.
"""
import re
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from hp41_raw_compile import normalise, strip_steps
from hp41_rom_listing import list_raw


def source_lines(text):
    lines = [l.split(";")[0].rstrip() for l in text.splitlines()]
    return [l.strip() for l in strip_steps(lines) if l.strip()]


def display_form(line):
    """The ROM's display text for one listing line (without the step number)."""
    line = line.strip().lstrip("\u25c6\u2666 ")
    m = re.fullmatch(r"(\u22a2|\|-)?\s*[\"\u201c\u201f](.*)[\"\u201d]", line)
    if m:                                            # text: the opening quote and every glyph outside ASCII show as '?'
        body = (("\u22a2" if m.group(1) else "") + m.group(2)).replace("|-", "\u22a2")
        body = re.sub(r"\\x([0-9A-Fa-f]{2})", lambda g: chr(int(g.group(1), 16)), body)
        return "?" + "".join(c if 32 <= ord(c) < 127 else "?" for c in body)
    gl = re.fullmatch(r'(LBL|GTO|XEQ)\s+"(.*)"', line.strip(), re.I)
    if gl:                                           # global names keep their case; the quote shows as '?'
        name = re.sub(r"\\x([0-9A-Fa-f]{2})", lambda g: chr(int(g.group(1), 16)), gl.group(2))
        return gl.group(1).upper() + "?" + "".join(c if 32 <= ord(c) < 127 else "?" for c in name)
    s = normalise(line)
    if s.upper().startswith("BYTES"):
        return None                                  # synthetic: no mnemonic to compare
    s = s.replace('|-"', '"')
    s = re.sub(r'"(.*?)"?$', r"?\1", s, count=1) if '"' in s else s   # the opening quote shows as '?', no closing one
    if not s.startswith("?"):
        local = re.fullmatch(r"(LBL|GTO|XEQ)\s+([a-e])", s)     # local labels a-e show in lower case
        s = re.sub(r"^(-?[\d.]*)\s*E\s*(-?\d*)$", r"\1E\2", s, flags=re.I)
        s = s.upper()
        if s in (".END.",):
            s = "END"
        if local:
            s = local.group(1) + " " + local.group(2)
        s = s.replace("SIGMA+", "?+").replace("SIGMA-", "?-").replace("SIGMAREG", "?REG").replace("CLSIGMA", "CL?")
        s = s.replace("X^2", "X?2").replace("Y^X", "Y?X").replace("E^X-1", "E?X-1").replace("E^X", "E?X")
        s = s.replace("10^X", "10?X").replace("ENTER^", "ENTER?").replace("X#", "X?")
        s = re.sub(r"\bR\^", "R?", s)
        s = re.sub(r"^(GTO|XEQ|LBL) \?", r"\1?", s)
        s = s.replace("SQRT(X)", "SQRT")
        s = re.sub(r"^(-?[\d.]*)E(-?\d*)$", r"\1 E\2", s)
    return s


def main(tool, kml, listing, raw, *modules):
    size = None
    if modules and modules[0].startswith("size="):
        size, modules = modules[0][5:], modules[1:]
    src = source_lines(Path(listing).read_text(encoding="utf-8"))
    code = Path(raw).read_bytes()
    # always start from a dummy label: the program's own first label may hold characters the keyboard
    # cannot type into the GTO (lower case, '/', ...)
    label, inject = "NPCHK", 1
    first = re.fullmatch(r'LBL\s+"([A-Z]{1,7})"', normalise(src[0]).strip())
    if size and first:                   # a program that nearly fills memory cannot take the dummy label
        label, inject = first.group(1), 0
    else:
        code = bytes([0xC0, 0x00, 0xF6, 0x00]) + b"NPCHK" + code
    shown = list_raw(tool, kml, code, len(src) + inject, label=label, modules=modules, size=size)
    bad = 0
    for i, line in enumerate(src, 1):
        want = display_form(line)
        if want is not None:
            want = want.strip()            # the ROM's text line is shown without trailing spaces
        got = shown[i - 1 + inject]
        rest = re.sub(r"^\d{1,3} ?", "", got).strip()
        if want is None:
            continue
        # a line wider than the 12-character display shows only as much as fits
        long_text = want.startswith("?") and len(want) > 12     # a long text scrolls: the ROM may show only its first part
        if rest != want and not ((len(got) >= 10 or (long_text and len(rest) >= 4)) and want.startswith(rest)):
            bad += 1
            print(f"line {i}: listing {line!r} -> expected shown {want!r}, ROM shows {rest!r}")
    print(f"{len(src)} line(s) checked, {bad} mismatch(es)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
