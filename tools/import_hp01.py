#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Import the panamatik HP-01 microcode listings into an NCD model.

Usage: import_hp01.py HP01.obj HP01p.obj --output 01.ncd [--patent]

The listings are "AAAA: WWWW mnemonic" text (octal). Provenance and
SHA-256 hashes are recorded in doc/native/hp01-sources.md; the caller
is responsible for having obtained the files legitimately.

Without --patent the NCD runs the production microcode (HP01.obj, the
model's own 01.ncd); with it the prototype microcode of US Patent
4,158,285 (HP01p.obj), a firmware of the 01 offered beside 01.ncd as
01-patent.ncd (tools/prepare_models.py FIRMWARE, native/firmware.c).
"""
import argparse
import hashlib
from pathlib import Path


def load(path):
    rom = {}
    for line in Path(path).read_text(encoding="latin-1").splitlines():
        if ":" not in line:
            continue
        pre, rest = line.split(":", 1)
        a = pre.split("-")[-1].strip()
        words = rest.strip().split()
        if not words:
            continue
        w = words[0]
        try:
            addr = int(a, 8)
            word = int(w, 8)
        except ValueError:
            continue
        if not 0 <= addr < 4096 or not 0 <= word < 1024:
            raise ValueError(f"out-of-range ROM address or word: {line.strip()}")
        if addr in rom:
            raise ValueError(f"duplicate ROM address {addr:o}")
        rom[addr] = word
    return rom


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("release")
    ap.add_argument("patent_listing")
    ap.add_argument("--output", required=True)
    ap.add_argument("--patent", action="store_true",
                    help="embed the patent (prototype) microcode")
    args = ap.parse_args()

    path = args.patent_listing if args.patent else args.release
    rom = load(path)
    expected = 2304 if args.patent else 2048
    if set(rom) != set(range(expected)):
        raise SystemExit(f"expected exactly {expected} contiguous ROM words in {path}")
    digest = hashlib.sha256(Path(path).read_bytes()).hexdigest()
    pages = sorted({a >> 8 for a in rom})

    locs = "\n    ".join(
        f'<loc addr="{a:05o}" data="{w:05o}"/>' for a, w in sorted(rom.items())
    )
    memories = []
    for page in pages:
        base = page << 8
        clock = ('<inst_clock osc_type="LC" freq="153600" />'
                 if page == pages[0] else '')
        mem = (f'<chip id="rom_{page}" type="cricket_rom">{clock}'
               f'<memory addr_space="inst" banks="0" '
               f'base_addr="{base:05o}" size="00400">')
        mem += "\n    " + "\n    ".join(
            f'<loc addr="{a:05o}" data="{w:05o}"/>'
            for a, w in sorted(rom.items()) if (a >> 8) == page)
        mem += "\n    </memory>\n  </chip>"
        memories.append(mem)

    # keyboard: the 28 production keys (codes from the emulator key
    # table); identity hw mapping, the cricket CPU takes the raw code.
    # The patent keyboard differs in two of them (the patent's "Summary
    # of Key Sequences": a and p for AM and PM, no % key): its C is at
    # 041, where the production watch has %, and its "a" (AM) key at 071,
    # where the production watch has C (ROM 0's key table: 041 DSPOFF,
    # GOTO CLEAR; 071 GOROMD 5, GOTOX AM). The skins send their legends'
    # production codes, so the patent NCD exchanges the two hardware
    # codes: the skin's C stays the clear key and its % key is the a key.
    keys = [15, 14, 12, 11, 9, 7, 6, 4, 3, 1, 31, 30, 28, 27, 25,
            54, 55, 57, 59, 33, 35, 36, 38, 39, 51, 52, 60, 62]
    swapped = {0o71: 0o41, 0o41: 0o71} if args.patent else {}
    keyboard = "\n  <keyboard>"
    for code in keys:
        keyboard += f'\n    <key user_keycode="{code}" hw_keycode="{swapped.get(code, code):03o}"/>'
    keyboard += "\n  </keyboard>"

    variant = 1 if args.patent else 0
    ncd = f"""<?xml version='1.0' encoding='utf-8'?>
<calcdef version="1.0" arch="cricket" platform="cricket" model="01"
  arch_variant="{variant}"
  copyright="HP-01 microcode listing; see doc/native/hp01-sources.md"
  license="Reference only; no license is granted">
  {'  '.join(memories)}
  {keyboard}
</calcdef>
"""
    Path(args.output).write_text(ncd, encoding="utf-8")
    print(f"{path}: sha256 {digest}")
    print(f"{len(rom)} words, {len(pages)} pages -> {args.output}")


if __name__ == "__main__":
    main()
