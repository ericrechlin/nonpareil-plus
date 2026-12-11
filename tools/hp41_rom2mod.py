#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Convert an HP-41 ROM image (.ROM) into a module file (.MOD, MOD1).

A .ROM file is one or more 4K pages, each 4096 ten-bit words stored as
big-endian 16-bit numbers (8192 bytes a page): the dump format V41 and the
MLDL tools read. A MOD1 file is the format of Warren Furlow's MODFile
(src/mod1_file.h): a 729-byte header (FileFormat "MOD1", Title, Version,
PartNumber, Author, Copyright, License, Comments, Category, Hardware,
MemModules, XMemModules, Original, AppAutoUpdate, NumPages, HeaderCustom),
then a 5188-byte record per page (Name, ID, Page, PageGroup, Bank, BankGroup,
RAM, WriteProtect, FAT, the image as 1024 groups of four words in five bytes,
PageCustom). Strings end with a zero and unused bytes are zero.

A module can come as several .ROM files, its pages in order: a file named
NAME.ROM@N is bank N (2-4) of the page before it (a bank-switched page).

The page layout, counting each page once whatever its banks:
  - one page: any port page (Page 0x1F), or the fixed page --page gives;
  - two pages: the lower and the upper page of one port (0x2F, 0x3F, PageGroup 1);
  - more: in file order from a port's lower page (0x6F, PageGroup 1).
Every page is ROM and not write-protected; a page without banks is bank 1,
and when a module has banks every record is in BankGroup 1 (as V41's
Advantage Pac). FAT is 1 when the page starts with an XROM number (0-31) and
a function count (1-64). Name is the .ROM file's name without its extension,
ID the page's revision as the ROM stores it at 0xFFE..0xFFB (four LCD
characters, "DA4E"). The words are copied unchanged (Original 1); nothing is
recomputed, not even the checksum word.

A word above 0x3FF is refused: the image is not a .ROM dump (or is
little-endian). --low-10-bits keeps the low ten bits of each word instead,
the bits the HP-41 reads: an image saved from a 16-bit memory, such as the
HP-41CL's, may carry others the calculator never sees (the HEPAX Periodic
Table's pages have 17 such words in their data).

    python3 tools/hp41_rom2mod.py IN.ROM [IN2.ROM[@BANK] ...] OUT.MOD --title T [--version V]
        [--part P] [--author A] [--copyright C] [--license L] [--comments C]
        [--category 5] [--page N] [--low-10-bits]
    python3 tools/hp41_rom2mod.py --check   # rebuild every conversion of
        # roms/41-modules/rom-conversions.tsv from its bundled MOD's own words
        # and compare it byte for byte
"""
import argparse
import csv
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONVERSIONS = ROOT / 'roms/41-modules/rom-conversions.tsv'
HEADER_SIZE, PAGE_SIZE, PAGE_WORDS = 729, 5188, 4096
# The ID characters: the display's first 64 (V41 MODFile.c's LCD table)
LCD = '@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_ !"#$%&\'()*+,-./0123456789:;<=>?'
FIELDS = (('title', 50), ('version', 10), ('part', 20), ('author', 50), ('copyright', 100),
          ('license', 200), ('comments', 255))


def rom_words(data, low_10_bits=False):
    """The pages of a .ROM image as lists of 4096 words (with low_10_bits, each word's low ten bits)."""
    if not data or len(data) % (2 * PAGE_WORDS):
        raise ValueError(f'{len(data)} bytes: not a whole number of 4K pages (8192 bytes each)')
    words = [(data[2 * i] << 8) | data[2 * i + 1] for i in range(len(data) // 2)]
    if low_10_bits:
        words = [w & 0x3ff for w in words]
    if any(w > 0x3ff for w in words):
        raise ValueError('a word is above 0x3FF: not a big-endian .ROM image')
    return [words[i:i + PAGE_WORDS] for i in range(0, len(words), PAGE_WORDS)]


def text(value, size, what):
    raw = value.encode('latin-1')
    if len(raw) >= size:
        raise ValueError(f'{what} is {len(raw)} bytes; the field holds {size - 1}')
    return raw + bytes(size - len(raw))


def revision(words):
    return ''.join(LCD[w & 0x3f] for w in (words[0xffe], words[0xffd], words[0xffc], words[0xffb]))


def has_fat(words):
    return words[0] <= 31 and 1 <= words[1] <= 64


def pack(words):
    out = bytearray()
    for k in range(0, PAGE_WORDS, 4):
        w0, w1, w2, w3 = words[k:k + 4]
        out += bytes((w0 & 0xff, (w0 >> 8) | ((w1 << 2) & 0xfc), (w1 >> 6) | ((w2 << 4) & 0xf0),
                      (w2 >> 4) | ((w3 << 6) & 0xc0), w3 >> 2))
    return bytes(out)


def convert(data, name, fields, category=5, page=None):
    """MOD1 bytes for the .ROM image data; name is the page records' Name."""
    return convert_files([(name, 1, data)], fields, category, page)


def convert_files(images, fields, category=5, page=None, low_10_bits=False):
    """MOD1 bytes for the .ROM images [(name, bank, data)], in page order: a bank 2-4
    image is that bank of the page before it. name is its page records' Name."""
    records = []                        # (name, bank, words)
    for name, bank, data in images:
        for words in rom_words(data, low_10_bits):
            if bank != 1 and not (records and records[-1][1] == bank - 1):
                raise ValueError(f'{name}: bank {bank} does not follow bank {bank - 1} of a page')
            records.append((name, bank, words))
    count = sum(1 for _, bank, _ in records if bank == 1)
    if len(records) > 255:
        raise ValueError('more than 255 pages')
    if page is not None and (count != 1 or not 0 <= page <= 0xf):
        raise ValueError('--page fixes the page of a one-page ROM (0-15)')
    banked = any(bank != 1 for _, bank, _ in records)
    head = b'MOD1\0'
    for key, size in FIELDS:
        head += text(fields.get(key, ''), size, key)
    head += bytes((category, 0, 0, 0, 1, 0, len(records))) + bytes(32)
    assert len(head) == HEADER_SIZE
    out = bytearray(head)
    i = -1
    for name, bank, words in records:
        i += bank == 1
        if count == 1:
            position, group = (0x1f if page is None else page), 0
        elif count == 2:
            position, group = (0x2f, 0x3f)[i], 1
        else:
            position, group = 0x6f, 1
        record = text(name, 20, 'name') + text(revision(words), 9, 'ID')
        record += bytes((position, group, bank, 1 if banked else 0, 0, 0, 1 if has_fat(words) else 0))
        record += pack(words) + bytes(32)
        assert len(record) == PAGE_SIZE
        out += record
    return bytes(out)


def rom_specs(cell):
    """[(file, bank)] of a rom_file cell or command line: files separated by spaces, NAME@N for bank N."""
    out = []
    for item in cell.split():
        file, _, bank = item.partition('@')
        out.append((file, int(bank) if bank else 1))
    return out


def mod_words(data):
    """The images of a MOD1 file's pages, as .ROM bytes (the inverse of convert)."""
    out = bytearray()
    for i in range(data[696]):
        img = data[HEADER_SIZE + i * PAGE_SIZE + 36:HEADER_SIZE + i * PAGE_SIZE + 36 + 5120]
        for k in range(1024):
            p = img[5 * k:5 * k + 5]
            for w in (p[0] | (p[1] & 3) << 8, (p[1] >> 2) | (p[2] & 0xf) << 6,
                      (p[2] >> 4) | (p[3] & 0x3f) << 4, (p[3] >> 6) | p[4] << 2):
                out += bytes((w >> 8, w & 0xff))
    return bytes(out)


def conversions():
    """The rows of rom-conversions.tsv. rom_file lists the .ROM files of a module of several
    (rom_specs); rom_sha256 is the SHA-256 of their words in that order (the MOD's records'),
    and source the collection they come from."""
    with CONVERSIONS.open(encoding='utf-8', newline='') as f:
        rows = [r for r in csv.DictReader((line for line in f if not line.startswith('#')), delimiter='\t')]
    for r in rows:
        r['page'] = int(r['page'], 0) if r['page'] else None
        r['category'] = int(r['category'])
    return rows


def split_images(data, r):
    """[(name, bank, bytes)] of a row's .ROM files from its MOD's words (data, mod_words): a file
    holds the consecutive records of its Name and bank."""
    specs, mod, out, at = rom_specs(r['rom_file']), (ROOT / 'roms/41-modules' / r['file']).read_bytes(), [], 0
    names = [mod[HEADER_SIZE + i * PAGE_SIZE:HEADER_SIZE + i * PAGE_SIZE + 20].split(b'\0')[0].decode('latin-1')
             for i in range(mod[696])]
    for file, bank in specs:
        n = 0
        while at + n < len(names) and names[at + n] == Path(file).stem[:19] and (n == 0 or bank == 1):
            n += 1
            if len(specs) == 1:     # one file: every record is its
                n = len(names)
                break
        out.append((Path(file).stem, bank, data[at * 2 * PAGE_WORDS:(at + n) * 2 * PAGE_WORDS], file))
        at += n
    return out


def convert_row(data, r):
    fields = {k: r[k] for k, _ in FIELDS}
    images = [(name, bank, part) for name, bank, part, _ in split_images(data, r)]
    return convert_files(images, fields, r['category'], r['page'])


def check():
    """Each conversion, redone from the bundled MOD's words, gives the same file."""
    import hashlib
    rows = conversions()
    for r in rows:
        mod = (ROOT / 'roms/41-modules' / r['file']).read_bytes()
        rom = mod_words(mod)
        if hashlib.sha256(rom).hexdigest() != r['rom_sha256']:
            raise SystemExit(f'{r["file"]}: its words are not those of {r["rom_file"]} (sha256 {r["rom_sha256"]})')
        if convert_row(rom, r) != mod:
            raise SystemExit(f'{r["file"]}: converting {r["rom_file"]} again gives another file')
        with tempfile.TemporaryDirectory() as d:   # and through the command line, as the file was made
            srcs = []
            for name, bank, part, file in split_images(rom, r):
                (Path(d) / file).write_bytes(part)
                srcs.append(str(Path(d) / file) + (f'@{bank}' if bank != 1 else ''))
            dst = Path(d) / r['file']
            args = srcs + [str(dst)] + [x for k, _ in FIELDS if r[k] for x in (f'--{k}', r[k])]
            args += ['--category', str(r['category'])] + (['--page', str(r['page'])] if r['page'] is not None else [])
            main(args)
            if dst.read_bytes() != mod:
                raise SystemExit(f'{r["file"]}: the command line gives another file')
    print(f'{len(rows)} converted modules: each is its .ROM image converted, byte for byte')


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('files', nargs='*', metavar='IN.ROM[@BANK] ... OUT.MOD')
    for key, size in FIELDS:
        ap.add_argument(f'--{key}', default='', help=f'MOD header {key} (at most {size - 1} bytes, Latin-1)')
    ap.add_argument('--category', type=int, default=5, help='MOD category (5: custom peripheral, the usual)')
    ap.add_argument('--page', type=lambda s: int(s, 0), help='fix a one-page ROM at this page (0-15)')
    ap.add_argument('--low-10-bits', action='store_true',
                    help='keep the low ten bits of each word, those the HP-41 reads (an image from a 16-bit memory)')
    ap.add_argument('--check', action='store_true', help='check every conversion of rom-conversions.tsv')
    args = ap.parse_args(argv)
    if args.check:
        return check()
    if len(args.files) < 2 or not args.title:
        ap.error('IN.ROM, OUT.MOD and --title are needed')
    *roms, mod = args.files
    fields = {k: getattr(args, k) for k, _ in FIELDS}
    try:
        images = [(Path(f).stem, bank, Path(f).read_bytes()) for f, bank in rom_specs(' '.join(roms))]
        out = convert_files(images, fields, args.category, args.page, args.low_10_bits)
    except ValueError as e:
        raise SystemExit(f'{" ".join(roms)}: {e}')
    Path(mod).write_bytes(out)
    print(f'{mod}: {(len(out) - HEADER_SIZE) // PAGE_SIZE} page(s) from {" ".join(roms)}')


if __name__ == '__main__':
    main()
