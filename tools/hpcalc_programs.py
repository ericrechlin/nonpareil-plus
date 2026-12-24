#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Community programs from the HP Calculator Archive for the Program Library
(pacs/programs-hpcalc/README.md).

The 15C pacs ship the authors' memory images for the HP 15C CE / 12C CE (2048
bytes: 256 little-endian 8-byte words of 14 nibbles). The calculator's program
memory is at word = RAM address - 2, from the program-start pointer (RAM 0x016,
word 36) to RAM 0xff; the memory partition (DIM (i), RAM 0x004) is word 18. The
step count (RAM 0x014, BCD) is not in the image: the CE recomputes it.

    hpcalc_programs.py decode IMAGE MODEL TITLE OUT
        The listing of a 15C image, read back through the calculator's own
        program display (np-pgf-tool readback): program registers, pointer,
        partition and a candidate count are written into a freshly powered
        calculator. The count is the one whose read-back listing, keyed in
        again, reproduces the image's pointer; then every program register
        must equal the image word for word.
    hpcalc_programs.py verify LISTING IMAGE [MODEL]
        Key LISTING in (the image's partition preset; CLEAR PRGM first) and
        require every nonzero program register to equal the image: the
        listing is exactly the authors' binary. CTest hpcalc-images.

Options: --tools DIR (np-pgf-tool; default build/native-small),
--calculators DIR (default build/all-calculators).
"""
import argparse
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]


def words(image):
    data = pathlib.Path(image).read_bytes()
    if len(data) != 2048:
        raise SystemExit(f'{image}: {len(data)} bytes, not a 2048-byte CE memory image')
    return [int.from_bytes(data[i * 8:i * 8 + 7], 'little') for i in range(256)]


def regs_text(items):
    return ''.join(f'{a:03x} {v:014x}\n' for a, v in items)


class Tool:
    def __init__(self, tools, calculators, model):
        self.pgf = str(pathlib.Path(tools) / 'np-pgf-tool')
        self.calcs, self.model = str(calculators), model
        self.tmp = pathlib.Path(tempfile.mkdtemp(prefix='np-hpcalc-'))

    def keyed(self, listing_text, preset):
        """RAM after keying a listing in (preset registers written first)."""
        f, p = self.tmp / 'l.txt', self.tmp / 'p.regs'
        f.write_text(listing_text)
        p.write_text(regs_text(preset))
        r = subprocess.run([self.pgf, 'ram', self.calcs, self.model, str(f), str(p)],
                           capture_output=True, text=True, timeout=600)
        if r.returncode:
            return None
        return {int(a, 16): int(v, 16) for a, v in (l.split() for l in r.stdout.splitlines() if len(l.split()) == 2)}

    def readback(self, registers, n):
        f = self.tmp / 'r.regs'
        f.write_text(regs_text(registers))
        r = subprocess.run([self.pgf, 'readback', self.calcs, self.model, str(f), str(n)],
                           capture_output=True, text=True, timeout=600)
        steps = [l for l in r.stdout.splitlines() if re.match(r'\d+ ', l)]
        return steps if r.returncode == 0 and len(steps) == n else None


def listing(model, title, steps, header=()):
    lines = [f'model: {model}', f'title: {title}', *header, '']
    for i, line in enumerate(steps, 1):
        lines.append(f'{i:03}  ' + ','.join(line.split()[1:]))
    return '\n'.join(lines) + '\n'


def decode(args):
    w = words(args.image)
    ptr = w[36]
    start = ptr & 0xff
    if not (0x40 <= start <= 0xff and 1 <= ptr >> 8 <= 7):
        raise SystemExit(f'{args.image}: program pointer {ptr:#x} is not a 15C one')
    prog = {a: w[a - 2] for a in range(start, 0x100)}
    partition = [(0x004, w[18])]
    t = Tool(args.tools, args.calculators, args.model)
    order = lambda v: ((v & 0xff) << 4) | (7 - (v >> 8))   # higher = program starts higher in memory
    lo, hi = max(1, (0x100 - start) * 7 // 2 - 2), (0x100 - start) * 7   # one or two bytes a step
    while lo <= hi:
        n = (lo + hi) // 2
        regs = [(0x016, ptr), (0x017, ptr), (0x014, int(str(n), 16))] + partition + sorted(prog.items())
        steps = t.readback(regs, n)
        ram = t.keyed(listing(args.model, args.title, steps), partition) if steps else None
        got = ram.get(0x016) if ram else None
        if got == ptr:
            bad = [f'{a:#x}' for a in prog if ram.get(a, 0) != prog[a]]
            if bad:
                raise SystemExit(f'{args.image}: {n} steps reproduce the pointer, but registers {bad} differ')
            pathlib.Path(args.out).write_text(listing(args.model, args.title, steps))
            print(f'{args.image}: {n} steps; every one of the {len(prog)} program registers equals the image')
            return 0
        if got is None or order(got) < order(ptr):
            hi = n - 1
        else:
            lo = n + 1
    raise SystemExit(f'{args.image}: no step count reproduces the image')


def verify(args):
    w = words(args.image)
    text = pathlib.Path(args.listing).read_text(encoding='utf-8')
    model = args.model or re.search(r'^model:\s*(\S+)', text, re.M).group(1)
    t = Tool(args.tools, args.calculators, model)
    ram = t.keyed(text, [(0x004, w[18])] if model.startswith('15c') else [])
    if ram is None:
        raise SystemExit(f'{args.listing}: the loader did not key it in on the {model}')
    prog = {a: v for a, v in ram.items() if 0x40 <= a <= 0xff and v}
    # The program occupies the top of memory: from its lowest nonzero register up.
    low = min(prog)
    bad = [f'{a:#x}' for a in range(low, 0x100) if ram.get(a, 0) != w[a - 2]]
    if bad:
        raise SystemExit(f'{args.listing}: program registers {bad} differ from {args.image}')
    print(f'PASS {pathlib.Path(args.listing).name}: {0x100 - low} program registers equal {pathlib.Path(args.image).name}')
    return 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--tools', default=str(ROOT / 'build/native-small'))
    p.add_argument('--calculators', default=str(ROOT / 'build/all-calculators'))
    sub = p.add_subparsers(dest='command', required=True)
    d = sub.add_parser('decode')
    for a in ('image', 'model', 'title', 'out'):
        d.add_argument(a)
    v = sub.add_parser('verify')
    v.add_argument('listing')
    v.add_argument('image')
    v.add_argument('model', nargs='?')
    args = p.parse_args()
    return decode(args) if args.command == 'decode' else verify(args)


if __name__ == '__main__':
    sys.exit(main())
