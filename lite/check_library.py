#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Load both forms of each selected Lite program and compare calculator memory."""
import argparse
import base64
import gzip
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from pack import pack_library, program_libraries
from program_library import build as build_program_library


def decode(model, archive):
    length, = struct.unpack_from("<I", archive)
    dictionary, books = json.loads(archive[4:4 + length])
    offset = 4 + length
    for _, _, programs, _ in books:
        for _, size, *_ in programs:
            data = archive[offset:offset + size]
            offset += size
            if model.startswith("41"):
                yield data
                continue
            text = [f"model: {model}"]
            slot, step = "", 0
            for row in data.rstrip(b"\0").split(b"\0"):
                tokens = [dictionary[code - 1] for code in row]
                if model == "95c":
                    next_slot = tokens.pop(0)
                    if next_slot != slot:
                        slot, step = next_slot, 0
                step += 1
                number = f"{slot}-{step:03}" if slot else f"{step:02}"
                text.append(f"{number}  {' '.join(tokens)}")
            yield ("\n".join(text) + "\n").encode()
    assert offset == len(archive)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runner", type=Path)
    parser.add_argument("calculators", type=Path)
    parser.add_argument("--release", action="store_true")
    parser.add_argument("--files", type=Path)
    args = parser.parse_args()
    libraries, _ = program_libraries()
    sources = build_program_library()
    models = sorted(libraries) if args.release else ("19c", "41cx", "95c")
    if args.files:
        for model in ("01", "35", "65", "67", "97"):
            assert '"library":' not in (args.files / f"{model}.html").read_text()
    with tempfile.TemporaryDirectory(prefix="lite-library-") as scratch:
        directory = Path(scratch)
        failed = False
        for model in models:
            books = libraries[model]
            package = pack_library(model, books)
            if args.files:
                page = (args.files / f"{model}.html").read_text()
                encoded = re.search(r'"library":"([^"]+)"', page)[1]
                embedded = gzip.decompress(base64.b85decode(encoded.replace(":", "<")))
                assert embedded == package
            entries = [entry for _, _, entries, _ in books for entry in entries]
            decoded = list(decode(model, package))
            assert len(decoded) == len(entries)
            pairs = []
            for i, (entry, data) in enumerate(zip(entries, decoded)):
                if not args.release and i:
                    break
                filename = entry[-1]
                source = directory / filename
                source.parent.mkdir(parents=True, exist_ok=True)
                source.write_bytes(sources[filename])
                compact = directory / f"{model}-{i}.compact"
                compact.write_bytes(data)
                pairs.append(f"{source}\t{compact}\n")
            run = subprocess.run([args.runner, args.calculators, model], input="".join(pairs), text=True)
            failed |= bool(run.returncode)
    return failed


if __name__ == "__main__":
    raise SystemExit(main())
