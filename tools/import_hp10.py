#!/usr/bin/env python3
"""Import the HP-10 firmware image from the x11-calc transcription.

This imports Tony Nixon's replacement firmware, not original HP microcode.
Nixon's replacement-project notes describe the original HP code as unavailable.
Mike Turner's x11-calc (GPL-3) transcribes the replacement firmware as the
``i_rom`` array in ``x11-calc-10.c``; its change log records corrections checked
against Nixon's listing.

This script extracts the array, verifies its shape, applies the changes in
hp10_patches.py (which make it behave as the Owner's Handbook shows), and writes the Nonpareil
woodstock object file (``OOOO:WWWW`` octal lines) used by ``ncd/10``.

Usage:
    python3 tools/import_hp10.py --source <x11-calc-10.c> --output ncd/10/10.rom

The source file can be fetched from
https://raw.githubusercontent.com/mike632t/x11-calc/070834b50b38e496e4c3a2826861f341d56faa38/src/x11-calc-10.c
Another file is refused: the provenance report names that revision.
"""

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from hp10_patches import PATCHES, patch
from provenance_source import check_source

# What 10.json names as the source: the upstream file and revision, whatever
# local copy is read. The SHA-256 makes sure the copy is that file.
SOURCE = "x11-calc src/x11-calc-10.c, revision 070834b50b38"
SOURCE_SHA256 = "7ba8c08a318d41b6e585b51ef6802cf1f776824536bbf095f8606b6e78ed3277"

WORDS = 0o3400  # x11-calc ROM_SIZE, octal literal in the source


def extract(source):
    match = re.search(r"int i_rom\[ROM_SIZE\]\s*=\s*\{(.*?)\};", source, re.S)
    if not match:
        raise SystemExit("i_rom array not found in source")
    body = re.sub(r"/\*.*?\*/", "", match.group(1))  # strip offset comments
    words = []
    for token in re.finditer(r"0[xX][0-9a-fA-F]+", body):
        value = int(token.group(0), 16)
        if value > 0x3FF:
            raise SystemExit("word out of 10-bit range: {:#x}".format(value))
        words.append(value)
    return words


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", required=True, help="x11-calc-10.c file")
    parser.add_argument("--output", required=True, help="output .rom path")
    parser.add_argument("--provenance", help="optional provenance JSON path")
    args = parser.parse_args()

    source = Path(args.source).read_text()
    digest = hashlib.sha256(source.encode()).hexdigest()
    if digest != SOURCE_SHA256:
        raise SystemExit("not {}: SHA-256 {}".format(SOURCE, digest))
    words = extract(source)
    if len(words) != WORDS:
        raise SystemExit("expected {} words, found {}".format(WORDS, len(words)))

    words = patch(words)
    text = "".join("{:04o}:{:04o}\n".format(i, w) for i, w in enumerate(words))
    Path(args.output).write_text(text)

    report = {
        "source": check_source(SOURCE),
        "source_sha256": digest,
        "words": len(words),
        "output": str(args.output),
        "output_sha256": hashlib.sha256(text.encode()).hexdigest(),
        "firmware": "Tony Nixon HP-10 reimplementation (original HP-10 "
        "microcode unavailable), as transcribed by x11-calc",
        "modified": "2026-12-18 and 2026-12-20, tools/hp10_patches.py: " + "; ".join(title for title, _ in PATCHES),
    }
    if args.provenance:
        Path(args.provenance).write_text(json.dumps(report, indent=2) + "\n")
    print(
        "wrote {} words to {} (sha256 {}...)".format(
            len(words), args.output, report["output_sha256"][:16]
        )
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
