#!/usr/bin/env python3
"""Strict Teenix NeWe/model-65 decoder; no bundled executable is used.

Opcode map is independently supported by 43 complete Greendyk overlaps.
Conversion alone is not numerical qualification or permission to bundle a card.
"""
import argparse
import hashlib
import json
import os
import tempfile
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ROOT / 'pacs/sources/teenix-hp65'
OPCODES = {int(k): v for k, v in json.loads((SOURCES / 'opcode-map.json').read_text()).items()}
ARCHIVE_SHA256 = '40306af80bfb827332486130f09534ffecd52f90f010874e0e7a5ae78e6ff577'


def decode(raw):
    """Return title, bitmap reference, 100 codes; reject ambiguous envelopes."""
    if not 100 < len(raw) < 4096:
        raise ValueError('invalid envelope size')
    text = bytes(b ^ 0x55 for b in raw).decode('ascii')
    match = re.fullmatch(r'NeWe\r([0-9]+)\r65\r\n([^\r\n]*)\r\n([^\r\n]+)\r\n((?:[0-9]+\r\n){101})', text)
    if not match:
        raise ValueError('expected NeWe model 65 envelope and 100 steps plus checksum')
    size, bitmap, title, body = match.groups()
    # Size excludes "NeWe\r" plus its own decimal field and CR separator.
    if int(size) != len(raw) - 6 - len(size):
        raise ValueError('envelope length mismatch')
    values = list(map(int, body.splitlines()))
    if not 0 <= values[-1] <= 255 or sum(values) % 256:
        raise ValueError('checksum mismatch')
    if any(code not in OPCODES for code in values[:-1]):
        raise ValueError('unqualified opcode (including controller markers)')
    return title, bitmap, values[:-1]


def convert(raw):
    title, bitmap, codes = decode(raw)
    return ('PROG 100\n' + ''.join(f'{i:03}: {OPCODES[c]}\n' for i, c in enumerate(codes, 1))).encode('ascii')


def write_atomic(path, data):
    """Keep an existing destination intact if temporary-file writing fails."""
    path = Path(path)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, prefix="." + path.name + ".", delete=False) as output:
            temporary = Path(output.name)
            output.write(data)
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary, path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    raw = args.source.read_bytes()
    result = convert(raw)
    write_atomic(args.output, result)
    print(json.dumps({'source_sha256': hashlib.sha256(raw).hexdigest(),
                      'output_sha256': hashlib.sha256(result).hexdigest(),
                      'status': 'converted; numerical verification still required'}))


if __name__ == '__main__':
    main()
