#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare every ROM-rendered program name with the handbook legends in the pixels."""
import argparse
import subprocess
import sys
import tempfile
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / "tests/dm-style"

# Read the source sheet directly, independently of the generated C font and layout.
# A digit in the sheet has the same shape as the corresponding numeric LCD digit.
SHEET = ("ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "abcdefghijklm", "nopqrstuvwxyz",
         "0123456789−+#", " /√≤≥<>=≠→←↓↑", "!%()ΣπΔ′?÷×∫@", "¯^ŷ↕²ˣ⁻¹◀▶₀ⱼ…")


def reference_font():
    sheet = (FIXTURES / "pixelfont.txt").read_text().splitlines()
    font = {}
    for row, chars in enumerate(SHEET):
        for col, char in enumerate(chars):
            if char == " ":
                continue
            x, y = 6 * col, 8 * row
            width = 6 if char == "⁻" else 5
            font[char] = [(dx, dy) for dy in range(8) for dx in range(width)
                          if sheet[y + dy][x + dx] == "#"]
    font[" "] = []
    font["'"] = font["′"]
    # Standalone radix marks centered in a text cell, with the numeric shapes.
    font["."] = [(2, 5), (2, 6)]
    font[","] = [(2, 6), (1, 7)]
    return font


def expected_rows(name, width, font):
    name = name.replace("x\u0304", "¯").replace("x\u0302", "^").replace("ʸₓ", "@")
    name = unicodedata.normalize("NFC", name)
    assert len(name) <= 14, name
    rows = [["."] * width for _ in range(8)]
    for i, char in enumerate(name):
        left = 84 - 6 * (len(name) - i)
        for dx, dy in font[char]:
            rows[dy][left + dx] = "#"
    return ["".join(row) for row in rows]


def audit(frames):
    font = reference_font()
    names = {}
    for model in ("10c", "11c", "12c", "15c", "16c"):
        names[model, ""] = "Program Top"
        for line in (FIXTURES / f"steps-{model}.txt").read_text().splitlines():
            if line and not line.startswith("#"):
                _, codes, legend = line.split("	")
                names[model, codes] = legend
    failures = 0
    for record in frames.read_text().splitlines():
        model, codes, pixels = record.split("\t")
        name = names.pop((model, codes))
        rows = pixels.split("/")
        want = expected_rows(name, len(rows[0]), font)
        if rows[:8] != want:
            diff = sum(a != b for row, ref in zip(rows, want) for a, b in zip(row, ref))
            print(f"{model} [{codes}] {name}: {diff} pixels differ")
            failures += 1
    if names:
        raise ValueError(f"Missing frames: {sorted(names)}")
    print(f"{failures} program names differ from the reference")
    return int(bool(failures))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--frames", type=Path)
    parser.add_argument("command", nargs="*")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        frames = args.frames or Path(tmp) / "frames.tsv"
        if args.command:
            subprocess.run([*args.command, frames], check=True)
        sys.exit(audit(frames))
