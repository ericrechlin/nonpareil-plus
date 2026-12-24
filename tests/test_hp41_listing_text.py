# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the original release hashes, independent assembler and native text round trip."""
from pathlib import Path
import hashlib
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tools'))
from ul_41 import compile_one

assembler = [sys.argv[1], '--assemble']
for source, expected in (
    (b'BYTES 20 RCL 00', b'\x20'),
    (b'RCL 00 BYTES 20', b'\x20'),
    (b'BYTES 20 21', b'\x20\x21'),
    (b'PAUSE', b'\x89'),
    (b'PSE', b'\x89'),
):
    result = subprocess.run(assembler, input=source, capture_output=True, check=True)
    assert result.stdout == expected + b'\xc0\x00\x0d', (source, result.stdout)
# The spellings printed listings and synthetic programs use.
for source, expected in (
    ('|-"  @"', 'f4 7f 20 20 40'),
    ('├"  @"', 'f4 7f 20 20 40'),
    ('⊢"  @"', 'f4 7f 20 20 40'),
    ('⊦"  @"', 'f4 7f 20 20 40'),
    ('>"  @"', 'f4 7f 20 20 40'),
    ('"├  @"', 'f4 7f 20 20 40'),
    ('">A"', 'f2 3e 41'),
    ('X=NN?', 'a6 79'),
    ('X≠NN?', 'a6 7a'),
    ('X#NN?', 'a6 7a'),
    ('X<NN?', 'a6 7b'),
    ('X≤NN?', 'a6 7c'),
    ('X>NN?', 'a6 7d'),
    ('X>=NN?', 'a6 7e'),
    ('XROM 25,57', 'a6 79'),
    ('ΣREG?', 'a6 78'),
    ('RCL M', '90 75'),
    ('STO N', '91 76'),
    ('ASTO O', '9a 77'),
    ('X<> d', 'ce 7e'),
    ('SF IND Y', 'a8 f2'),
    ('ST+10', '92 0a'),
    ('ST- 08', '93 08'),
    ('ST/08', '95 08'),
    ('SF09', 'a8 09'),
    ('"\\x00\\xFF"', 'f2 00 ff'),
):
    result = subprocess.run(assembler, input=source.encode(), capture_output=True)
    code = bytes.fromhex(expected)
    assert result.stdout == code + b'\xc0\x00\x0d', (source, result.stdout, result.stderr)
    # export and import again: the same bytes
    listing = subprocess.run([sys.argv[1]], input=result.stdout, capture_output=True)
    assert listing.returncode == 0 and listing.stdout == result.stdout, (source, listing.stderr)
result = subprocess.run(assembler, input=b'BYTES 20 RCL 01', capture_output=True)
assert result.returncode == 1
assert b'Line 1: listing has HP-41 bytes 20, but the mnemonic RCL 01 encodes 21.' in result.stderr

books = root / 'pacs/programs-ul-41'
seen = set()
raw_size = source_size = 0
for row in (books / 'RAW-SHA256SUMS').read_text().splitlines():
    digest, name = row.split('  ', 1)
    listing = (books / name).with_suffix('.txt')
    assert listing not in seen
    seen.add(listing)
    header = listing.read_text(encoding='utf-8').splitlines()[:3]
    for line, field in zip(header, ('model', 'title', 'source'), strict=True):
        assert line.startswith(f'; {field}: ') and line.split(':', 1)[1].strip(), (name, field)
    raw = compile_one(listing)
    assert hashlib.sha256(raw).hexdigest() == digest, name
    native = subprocess.run([sys.argv[1], "--assemble"], input=listing.read_bytes(), capture_output=True, check=True)
    assert native.stdout == raw, name
    result = subprocess.run([sys.argv[1]], input=raw, capture_output=True)
    assert result.returncode == 0 and result.stdout == raw, (name, result.stderr.decode(errors='replace')[:400])
    raw_size += len(raw)
    source_size += listing.stat().st_size
assert seen == set(books.glob('*/*.txt'))
print(f'{len(seen)} HP-41 listings round-trip byte-exact. {raw_size} RAW bytes, {source_size} UTF-8 source bytes.')
