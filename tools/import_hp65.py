#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate Laporte's archived HP-65 listing and emit Classic object words.

The listing address is GROUP, ROM, PC (one, one, three octal digits),
not a flat octal address. The unused ninth bit of PC must not create a gap.
This imports firmware only; it does not claim HP-65 hardware support.
"""
import argparse
import hashlib
import json
import re
import zipfile
from pathlib import Path

ARCHIVE_SHA256 = "e5870d85150390c5d95e21ff7f0a8db5c81ca24c7de05741d6e27e687c5dd541"
LISTING_SHA256 = "4d1bd20a94176b03f16942b8912f20e2cb07c688d05caabbae6e2be6d47c3dc8"
SOURCE = "https://archived.hpcalc.org/laporte/hp65.zip"


def decode_listing(data):
    words = {}
    for line in data.decode("ascii").splitlines():
        match = re.match(r"^\d+\s+L([01])([0-7])([0-7]{3}):\s+([.1]{10})(?![.1])", line)
        if not match:
            if re.match(r"^\d+\s+L", line):
                raise ValueError("Malformed addressed listing line")
            continue
        group, rom, pc = (int(value, 8) for value in match.groups()[:3])
        if pc > 255:
            raise ValueError("PC exceeds eight bits")
        address = (group << 11) | (rom << 8) | pc
        if address in words:
            raise ValueError("Duplicate ROM address")
        words[address] = int(match[4].replace(".", "0"), 2)
    if set(words) != set(range(3072)):
        raise ValueError("Expected exactly twelve complete 256-word ROMs")
    return words


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.archive.stat().st_size > 1024 * 1024:
        raise ValueError("Archive exceeds one MiB")
    raw = args.archive.read_bytes()
    if hashlib.sha256(raw).hexdigest() != ARCHIVE_SHA256:
        raise ValueError("Archive does not match the inspected reference")
    with zipfile.ZipFile(args.archive) as archive:
        info = archive.getinfo("hp65.lst")
        if info.file_size > 1024 * 1024:
            raise ValueError("Listing exceeds one MiB")
        data = archive.read(info)
    if hashlib.sha256(data).hexdigest() != LISTING_SHA256:
        raise ValueError("Listing does not match the inspected reference")
    words = decode_listing(data)
    output = "".join(f"{address:04o}:{word:04o}\n" for address, word in sorted(words.items()))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(output, encoding="ascii")
    report = {"source": SOURCE, "archive_sha256": ARCHIVE_SHA256,
              "listing_sha256": LISTING_SHA256, "words": len(words),
              "object_sha256": hashlib.sha256(output.encode("ascii")).hexdigest(),
              "address_mapping": "(group << 11) | (rom << 8) | pc",
              "status": "firmware reference; hardware implementation pending"}
    args.output.with_suffix(".json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"Validated {len(words)} HP-65 words: {args.output}")


if __name__ == "__main__":
    main()
