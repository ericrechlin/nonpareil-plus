#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate ncd/95c/95c-keys.asm, the reconstructed HP-95C's key table.

Source of truth: ncd/95c/95c-steps.tsv (the step bytes and their keycodes) and
ncd/95c/95c.ncd.tmpl (each 95C keycode's hardware keycode). Regenerate and
commit the output after changing either:

    python3 tools/gen_95c_tables.py
    python3 tools/gen_95c_tables.py --check   # the committed files are current

The key table (bank 1, block @12, @5000-@5377): the 95C's decoder (kd95 in
95c-decode.asm) jumps to the offset of the key's hardware keycode, which the
template makes its handbook keycode (0x35 for STO). Each key's slot jumps to
a handler that loads C with the key's data and goes to kd_got:

    C[5:4] the step byte of the key alone, C[3:2] after f, C[1:0] after g;
    C[8], C[7], C[6] (alone, f, g): 1 if that byte is instead a special action
    (SPECIAL below), such as a prefix;
    C[9]: the key's class as an operand (CLASS below), 0 if none.

The decoder clears C and sets P to 5 before the jump, so a key with no special
action loads only its six byte digits.
"""
import csv
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STEPS = ROOT / 'ncd/95c/95c-steps.tsv'
TMPL = ROOT / 'ncd/95c/95c.ncd.tmpl'
OUT = ROOT / 'ncd/95c/95c-keys.asm'

# Special actions, by number (95c.asm kd_special).
SPECIAL = {'none': 0x00, 'f': 0x01, 'g': 0x02, 'STO': 0x03, 'RCL': 0x04, 'GTO': 0x05, 'GSB': 0x06,
           'SST': 0x07, 'LBL': 0x08, 'FIX': 0x09, 'SCI': 0x0a, 'ENG': 0x0b, 'BST': 0x0c, 'DELETE': 0x0d,
           'JUMP': 0x0e, 'PRINT A': 0x10, 'PRINT b': 0x11, 'PRINT C': 0x12, 'PRINT d': 0x13,
           'CLEAR A': 0x14, 'CLEAR b': 0x15, 'CLEAR C': 0x16, 'CLEAR d': 0x17,
           'EEX': 0x18, 'CHS': 0x19, 'CLX': 0x0f}
# (keycode, shift) -> special action; shift '' alone, 'f', 'g'. Every other
# (key, shift) is the step byte whose display is that key, or "none".
SPECIALS = {(61, ''): 'f', (62, ''): 'g', (35, ''): 'STO', (45, ''): 'RCL', (63, ''): 'GTO',
            (53, ''): 'GSB', (54, ''): 'SST',
            # steps with the 97's print rule (s3, "don't print": L14267, L14314, L14175)
            (23, ''): 'EEX', (22, ''): 'CHS', (55, ''): 'CLX',
            (61, 'f'): 'f', (62, 'f'): 'g', (61, 'g'): 'f', (62, 'g'): 'g',
            (63, 'f'): 'LBL', (21, 'f'): 'FIX', (22, 'f'): 'SCI', (23, 'f'): 'ENG', (54, 'f'): 'BST',
            (55, 'f'): 'DELETE', (63, 'g'): 'JUMP'}
for i, X in enumerate('AbCd'):
    SPECIALS[(31 + i, 'f')] = 'PRINT ' + X
    SPECIALS[(31 + i, 'g')] = 'CLEAR ' + X
# Operand classes (95c-decode.asm): what a key means after STO, RCL, GTO, ...
CLASS = {**{k: 1 for k in (65, 56, 57, 58, 46, 47, 48, 36, 37, 38)},   # a digit (its byte's low digit)
         66: 2, 59: 3, 49: 4, 39: 5, 24: 6,                          # . + - x /
         52: 7, 67: 8, 31: 9, 32: 10, 33: 11, 34: 12}                  # I, Sigma+, A b C d
DIGIT_KEY = {'0': 65, '1': 56, '2': 57, '3': 58, '4': 46, '5': 47, '6': 48, '7': 36, '8': 37, '9': 38}
LETTER_KEY = {'A': 31, 'b': 32, 'C': 33, 'd': 34}


def key_of(field):
    """The keycode of one display field: a two-digit keycode, a digit or a letter."""
    if field in DIGIT_KEY:
        return DIGIT_KEY[field]
    if field in LETTER_KEY:
        return LETTER_KEY[field]
    return int(field)


def tables():
    rows = [l.split('\t') for l in STEPS.read_text(encoding='utf-8').splitlines()
            if l and not l.startswith(('#', 'code'))]
    assert len(rows) == 256, len(rows)
    byte = {}
    for code, _print, display, *_ in rows:
        f = display.split()
        if len(f) == 1:
            shift, key = '', key_of(f[0])
        elif len(f) == 2 and f[0] in ('61', '62'):
            shift, key = {'61': 'f', '62': 'g'}[f[0]], key_of(f[1])
        else:
            continue                      # an operand form (STO n, FIX n, ...): the decoder composes it
        assert (key, shift) not in byte, (key, shift, code)
        byte[(key, shift)] = int(code, 16)
    hw = {int(m.group(1)): int(m.group(2), 16) for m in
          re.finditer(r'<key user_keycode="(\d+)"[^>]*hw_keycode="0x([0-9a-f]{2})"', TMPL.read_text())}
    assert len(hw) == 42, len(hw)
    keys = {}
    for key in sorted(hw):
        fields = []
        for shift in ('', 'f', 'g'):
            if (key, shift) in SPECIALS:
                assert (key, shift) not in byte or SPECIALS[(key, shift)] in ('EEX', 'CHS', 'CLX'), (key, shift)
                fields.append((1, SPECIAL[SPECIALS[(key, shift)]]))
            elif (key, shift) in byte:
                fields.append((0, byte[(key, shift)]))
            else:
                fields.append((1, SPECIAL['none']))
        keys[key] = fields
    # every step whose display is one key (with f or g) is on the keyboard once
    assert all(k in keys for k, _ in byte), 'a step on a key the 95C does not have'
    return hw, keys


def handler(key, fields, tail):
    """Assembly loading C for one key (P is 5 and C is clear on entry).
    Flags: C[6] after g, C[7] after f, C[8] alone, so that a key whose only
    special action is after g (the most common: no g function) loads the
    fewest digits."""
    flags = [f for f, _ in fields]          # alone, f, g
    cls = CLASS.get(key, 0)
    top = 9 if cls else 8 if flags[0] else 7 if flags[1] else 6 if flags[2] else 5
    digits = ([cls] if cls else []) + ([flags[0], flags[1], flags[2]][max(0, 8 - top):] if top > 5 else [])
    for _, b in fields:
        digits += [b >> 4, b & 15]
    out = [f'\tp <- {top}'] if top != 5 else []
    out += [f'\tload constant {d}' for d in digits]
    out.append(f'\tgo to {tail}')
    return out


def words(lines):
    return sum(1 for l in lines if l.startswith('\t') and not l.startswith('\t.'))


REMOTE = [('@14', 'ncd/95c/95c-keyh14.asm', 0o6400 - 0o6040), ('@15', 'ncd/95c/95c-keyh15.asm', 0o7000 - 0o6440),
          ('@16', 'ncd/95c/95c-keyh16.asm', 0o7400 - 0o7300)]


def generate():
    hw, keys = tables()
    head = ['; HP-95C (reconstructed) key table. GENERATED by',
            '; tools/gen_95c_tables.py from ncd/95c/95c-steps.tsv and ncd/95c/95c.ncd.tmpl;',
            '; do not edit. Included in bank 1 by 95c.asm; see the generator for the format.', '']
    assert all(h == int(str(k), 16) for k, h in hw.items()), 'hardware keycode = handbook keycode (template)'
    slots = {h: k for k, h in hw.items()}
    local_body = {k: handler(k, keys[k], 'kd_tail12') for k in keys}
    # gaps of block @12 (after the slots and the two-word tail at the first gap)
    gaps, o = [], 0
    while o < 256:
        if o in slots:
            o += 1
            continue
        n = min([x for x in slots if x > o], default=256) - o
        gaps.append([o, n])
        o += n
    # Every handler is in block @14 or @15; each slot jumps to a two-word
    # bridge in this block's gaps (local handlers would fragment the gaps).
    local, remote = {}, sorted(keys)
    bridges = {}
    for k in remote:
        g = next(g for g in gaps if g[1] >= 2)
        bridges[k] = g[0]
        g[0] += 2
        g[1] -= 2
    # remote handlers, block by block
    files, rest = [], list(remote)
    for blk, name, cap in REMOTE:
        body, used, placed = [f'kd_tail{blk[1:]}:', '\tdelayed rom @13', '\tgo to kd_got'], 2, []
        for k in list(rest):
            h = handler(k, keys[k], f'kd_tail{blk[1:]}')
            if used + words(h) + 2 <= cap:
                body += [f'kh_{k}:'] + h
                used += words(h)
                placed.append(k)
                rest.remove(k)
        files.append((blk, name, body, placed))
    if rest:
        sys.exit(f'95C key table: {len(rest)} handlers do not fit: {rest}')
    home = {k: blk for blk, _, _, placed in files for k in placed}
    # block @12, word by word
    words12 = {}
    for off, k in slots.items():
        target = f'kh_{k}' if k in local else f'kb_{k}'
        words12[off] = [f'\tgo to {target}\t\t; slot @{0o5000 + off:o}: key {k} (hw 0x{hw[k]:02x})']
    for k, off in local.items():
        for i, l in enumerate(local_body[k]):
            words12[off + i] = ([f'kh_{k}:'] if i == 0 else []) + [l]
    for k, off in bridges.items():
        words12[off] = [f'kb_{k}:', f'\tdelayed rom {home[k]}']
        words12[off + 1] = [f'\tgo to kh_{k}']
    out12 = head + ['\t.org @5000']
    last = max(words12)
    for off in range(last + 1):
        out12 += words12.get(off, ['\tnop'])
    out12 += [f'; the block is free from @{0o5000 + last + 1:o} (95c.asm places more decoder code there)']
    WRITE(OUT, '\n'.join(out12) + '\n')
    for blk, name, body, placed in files:
        WRITE(ROOT / name, '\n'.join(head[:3] + [f'; Key handlers in bank 1 block {blk} ({len(placed)} keys).', ''] + body) + '\n')
    return len(keys), len(local), {blk: len(p) for blk, _, _, p in files}


STALE = []


def WRITE(path, text):
    if '--check' in sys.argv:
        if not path.exists() or path.read_text(encoding='utf-8') != text:
            STALE.append(str(path.relative_to(ROOT)))
    else:
        path.write_text(text, encoding='utf-8')



def write_command_catalog():
    """Share stable displayed HP-95C step forms with the library translator."""
    rows = csv.DictReader(
        (line for line in STEPS.read_text(encoding='utf-8').splitlines() if not line.startswith('#')),
        delimiter='\t',
    )
    lines = [
        '/* SPDX-License-Identifier: GPL-2.0-or-later */',
        '/* Generated by tools/gen_95c_tables.py from ncd/95c/95c-steps.tsv. */',
        'static const struct { const char *codes, *name; } hp95c_commands[] = {',
    ]
    jumps = set()
    for row in rows:
        codes = row['display']
        if not codes:
            continue
        if codes.startswith('62 63 X'):
            jumps.add(codes[-1])
            continue
        label = row['keys']
        alternate = re.fullmatch(r'.+ \(or ((?:RCL|GSB) .+)\)', label)
        if alternate:
            label = alternate[1]
        lines.append(f'  {{{json.dumps(codes)}, {json.dumps(label, ensure_ascii=False)}}},')
    # The ROM stores a relative program offset. Listings display its destination letter.
    for program in 'AbCd':
        for digit in sorted(jumps):
            lines.append(f'  {{"62 63 {program}{digit}", "JUMP {program.upper()} {digit}"}},')
    lines.append('};')
    WRITE(ROOT / 'native' / 'program_commands_95c.inc', '\n'.join(lines) + '\n')


if __name__ == '__main__':
    n, local, remote = generate()
    write_command_catalog()
    if STALE:
        sys.exit('stale (run tools/gen_95c_tables.py): ' + ', '.join(STALE))
    print(f'95C key table: {n} keys, {local} handlers in block @12, the rest in {remote}')
