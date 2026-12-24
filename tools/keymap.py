#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the shared keyboard map from native/keymaps.txt.

  tools/keymap.py --write     regenerate native/keymap_table.h
  tools/keymap.py --check     fail if the header is stale or a KML key is unmapped
  tools/keymap.py --markdown  print the per-model tables for keyboard-mapping.md

Every KML under nui/ is read: each of its buttons must appear exactly once in
its layout, and no host key may select two calculator keys in one scheme.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'native' / 'keymaps.txt'
# Models that take typed text rather than a key map: the HP-75C's QWERTY
# keyboard (native/app.c hp75_type, as Emu75 maps the PC keyboard).
TYPED_MODELS = {'75c'}
HEADER = ROOT / 'native' / 'keymap_table.h'
PAPER_ADVANCE = 255  # NP_KEYMAP_PAPER_ADVANCE, a non-matrix control
TOPCATS = {'91', '92', '95c', '97'}
FACES = ROOT / 'pacs/adaptive/faces'

# Host key codes shared with native/app.c and the frontends.  Printable keys
# are their character (letters lowercase); the rest are named.
NAMED = {
    'Backspace': 8, 'Tab': 9, 'Enter': 13, 'Esc': 27, 'Space': 32,
    'Delete': 127, 'PageDown': 0x1100, 'BackTab': 0x1101,
}
for n in range(1, 13):
    NAMED[f'F{n}'] = 0x1000 + n
NAME_OF = {v: k for k, v in NAMED.items()}
DISPLAY = {'Backspace': 'Backspace', 'Tab': 'Tab', 'Enter': 'Enter',
           'Esc': 'Esc', 'Space': 'Space', 'Delete': 'Delete',
           'BackTab': 'Shift+Tab', 'PageDown': 'Page Down'}


def code_of(token):
    if token in NAMED:
        return NAMED[token]
    if len(token) != 1:
        raise ValueError(f'unknown host key {token!r}')
    return ord(token.lower())


def show(code):
    if code in NAME_OF:
        return DISPLAY.get(NAME_OF[code], NAME_OF[code])
    c = chr(code)
    return c.upper() if c.isalpha() else c


# Keys whose binding is the same in both schemes: digits, arithmetic, ENTER,
# correction, power and the shift prefixes.
FIXED = {
    '+': ['+'], '−': ['-'], '×': ['*'], '÷': ['/'], '.': ['.', ','],
    '•': ['.', ','], '+=': ['+', '=', 'Enter'],
    'ENTER↑': ['Enter'], 'ENTER': ['Enter'], 'SAVE↑': ['Enter'],
    '←': ['Backspace'], 'BSP': ['Backspace'], 'CE': ['Delete', 'Backspace'],
    'ON': ['Esc'],
}
SHIFT_KEYS = {1: 'Tab', 2: '`', 3: 'BackTab'}

# Semantic vocabulary in priority order: (legend, candidates, extras).  The
# first free candidate is taken; extras are added when free.
VOCABULARY = [
    ('SIN', 's', ''), ('COS', 'co', ''), ('TAN', 't', ''),
    ('EEX', 'ek', ''), ('x≷y', 'xw', ''), ('R/S', 'r', ' '),
    ('n', 'n', ''), ('i', 'i', ''), ('PV', 'v', ''), ('FV', 'f', ''),
    ('PMT', 'pm', ''), ('CHS', 'nc_', ''), ('STO', 'm', '='),
    ('RCL', 'lv', ''), ('√x', 'q', ''), ('yˣ', '^y', ''), ('xʸ', '^y', ''),
    ('1/x', '\\i', ''), ('R↓', 'dv', ''), ('R↑', 'u', ''),
    ('SST', ']', ''), ('BST', '[', ''), ('GTO', 'g', ''), ('GSB', 'bj', ''),
    ('LBL', 'lj', ''), ('RTN', 'j', ''), ('%', '%', ''), ('π', 'p', ''),
    ('Σ+', 'z', ''), ('ARC', 'a', ''), ('LN', 'l', ''), ('LOG', 'g', ''),
    ('x²', '@', ''), ('FIX', 'f', ''), ('DSP', 'd', ''), ('HEX', 'h', ''),
    ('OCT', 'o', ''), ('BIN', 'b', ''), ('PRINTx', 'p', ''),
    ('PRTx', 'p', ''), ('ŷ', 'y', ''), ('x̄', 'a', ''), ('S', 's', ''),
    ('T', 't', ''), ('MR', 'r', ''), ('M+', 'm', ''), ('M−', 'n', ''),
    ('↑', '^', ''), ('K', 'k', ''), ('M', 'm', ''), ('P/R', 'p', ''),
]
POOL = list('abcdefghijklmnopqrstuvwxyz') + list(";'[]=\\,") + \
    [f'F{n}' for n in range(1, 12)]


# Upstream KML scancode names -> host key tokens (keypad keys produce the
# same characters as the main keys, so they need no entry of their own).
KML_NAMES = {
    'period': '.', 'plus': '+', 'minus': '-', 'asterisk': '*', 'slash': '/',
    'Return': 'Enter', 'BackSpace': 'Backspace', 'Escape': 'Esc', 'Tab': 'Tab',
    'comma': ',', 'less': '<', 'greater': '>', 'equal': '=', 'question': '?',
    'apostrophe': "'", 'quotedbl': '"', 'percent': '%', 'semicolon': ';',
    'asciicircum': '^', 'bracketleft': '[', 'bracketright': ']',
    'space': 'Space', 'quoteleft': '`', 'exclam': '!', 'backslash': '\\',
    'at': '@', 'Delete': 'Delete',
}


def kml_legacy(path):
    """Simple `scancode "x" map 0 <code>` bindings of an upstream KML."""
    text = path.read_text(encoding='latin-1')
    out = []
    for m in re.finditer(r'scancode\s+"([^"]+)"\s+map\s+0\s+(-?\d+)\s+end', text):
        name = m.group(1)
        token = name if len(name) == 1 else KML_NAMES.get(name)
        if token is None and re.fullmatch(r'F\d+', name):
            token = name
        if token:
            out.append((code_of(token), int(m.group(2))))
    # Some KMLs name a character by its number: `scancode 99 map 0 22 end  # c - CHS`.
    for m in re.finditer(r'scancode\s+(\d+)\s+map\s+0\s+(-?\d+)\s+end', text):
        if 32 < int(m.group(1)) < 127:
            out.append((int(m.group(1)), int(m.group(2))))
    return out


class Key:
    def __init__(self, code, legend, label=None, shift=None, keys=()):
        self.code, self.legend, self.label = code, legend, label
        self.shift, self.keys = shift, list(keys)
        self.x = self.y = 0


class Layout:
    def __init__(self, name):
        self.name, self.models, self.keys, self.alpha_only = name, [], [], False
        self.legacy = []


def parse(path=SOURCE):
    layouts, cur = [], None
    for n, raw in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        line = raw.split('#', 1)[0].strip() if not raw.lstrip().startswith('#') else ''
        if not line:
            continue
        words = line.split()
        if words[0] == 'layout':
            cur = Layout(words[1]); layouts.append(cur)
        elif words[0] == 'model':
            cur.models += words[1:]
        elif words[0] == 'alpha-only':
            cur.alpha_only = True
        else:
            k = Key(int(words[0]), words[1])
            for w in words[2:]:
                name, _, value = w.partition('=')
                if name == 'label':
                    k.label = value
                elif name == 'shift':
                    k.shift = int(value)
                elif name == 'keys':
                    k.keys = value.split(',') if value != ',' else [',']
                else:
                    raise ValueError(f'{path}:{n}: unknown field {w}')
            cur.keys.append(k)
    return layouts


def kml_buttons(path):
    text = path.read_text(encoding='latin-1')
    model = re.search(r'^\s*model\s+"([^"]+)"', text, re.M).group(1)
    buttons = {}
    for b in re.finditer(r'^\s*button\s+(-?\d+)(.*?)\bend', text, re.M | re.S):
        off = re.search(r'offset\s+(-?\d+)\s+(-?\d+)', b.group(2))
        buttons[int(b.group(1))] = (int(off.group(1)), int(off.group(2))) if off else (0, 0)
    face = FACES / f'{model}-adaptive' / f'{model}.face'     # the Default face
    if not buttons and face.is_file():
        # An adaptive-only model (the HP-95C, reconstructed) has a KML without buttons:
        # its keys are the face's `key <code> x y w h` lines.
        for k in re.finditer(r'^key\s+(-?\d+)\s+(-?[\d.]+)\s+(-?[\d.]+)', face.read_text(encoding='utf-8'), re.M):
            buttons[int(k.group(1))] = (round(float(k.group(2))), round(float(k.group(3))))
    return model, buttons


def reading_order(layout):
    """Top-left first: left block before right block (Topcat), then rows by
    KML y (keys within 20 px share a row), then x."""
    keys = sorted(layout.keys, key=lambda k: (k.code < 0, k.y, k.x))
    rows, out = [], []
    for k in keys:
        if rows and (rows[-1][0].code < 0) == (k.code < 0) and abs(rows[-1][0].y - k.y) < 20:
            rows[-1].append(k)
        else:
            rows.append([k])
    for row in rows:
        out += sorted(row, key=lambda k: k.x)
    return out


def assign(layout):
    """Return {code: (semantic codes, alphabetic codes)}."""
    has_back = any(k.legend in ('←', 'BSP') for k in layout.keys)
    fixed = {}
    for k in layout.keys:
        f = []
        if k.shift:
            f.append(SHIFT_KEYS[k.shift])
        if k.legend.isdigit() and len(k.legend) == 1:
            f.append(k.legend)
        f += FIXED.get(k.legend, [])
        if k.legend == 'CLx':
            f += ['Delete'] + ([] if has_back else ['Backspace'])
        if k.label:
            f.append(k.label.lower())
        f += k.keys
        fixed[k.code] = [code_of(t) for t in dict.fromkeys(f)]
    used = set()
    for codes in fixed.values():
        for c in codes:
            if c in used:
                raise ValueError(f'{layout.name}: host key {show(c)} fixed twice')
            used.add(c)

    def fill(order_fn):
        taken, out = set(used), {k.code: list(fixed[k.code]) for k in layout.keys}
        order_fn(taken, out)
        return out

    def legacy_only(taken, out):
        codes = {k.code for k in layout.keys}
        for host, code in layout.legacy:
            if code in codes and host not in taken:
                out[code].append(host); taken.add(host)

    # Host keys other than letters that the Semantic map gives a key for what it
    # does (^ power, \\ 1/x, Space R/S, ...): the Alphabetic map keeps them.
    meant = {k.code: [] for k in layout.keys}

    def semantic(taken, out):
        if layout.alpha_only:
            legacy_only(taken, out)
            return
        by_legend = {}
        for k in layout.keys:
            by_legend.setdefault(k.legend, []).append(k)
        for legend, cands, extras in VOCABULARY:
            for k in by_legend.get(legend, []):
                if fixed[k.code] and not k.label:
                    continue
                for c in cands:
                    if ord(c) not in taken:
                        out[k.code].append(ord(c)); taken.add(ord(c)); break
                for c in extras:
                    code = NAMED['Space'] if c == ' ' else ord(c)
                    if code not in taken:
                        out[k.code].append(code); taken.add(code)
        # Keep the upstream KML bindings that do not collide (c = CHS and
        # e = EEX on many models, the 12C's n i [ p ] ...).
        codes = {k.code for k in layout.keys}
        for host, code in layout.legacy:
            if code in codes and host not in taken and host != NAMED['F12']:
                out[code].append(host); taken.add(host)
        for code, hosts in out.items():
            meant[code] = [c for c in hosts if c not in fixed[code] and not ord('a') <= c <= ord('z')]
        for pool in (None, POOL):  # letters of the legend first, then any
            for k in reading_order(layout):
                if out[k.code]:
                    continue
                letters = pool or [c.lower() for c in k.legend
                                   if c.isascii() and c.isalpha()]
                for t in letters:
                    c = code_of(t)
                    if c not in taken:
                        out[k.code].append(c); taken.add(c); break

    def alphabetic(taken, out):
        if layout.alpha_only:
            legacy_only(taken, out)
            return
        reserved = {c for hosts in meant.values() for c in hosts}
        for k in reading_order(layout):
            if out[k.code]:
                continue
            for t in POOL:
                c = code_of(t)
                if c not in taken and c not in reserved:
                    out[k.code].append(c); taken.add(c); break
        for code, hosts in meant.items():
            out[code] += [c for c in hosts if c not in taken]
            taken.update(hosts)

    sem, alpha = fill(semantic), fill(alphabetic)
    return {k.code: (sem[k.code], alpha[k.code]) for k in layout.keys}


def load(check_kml=True):
    layouts = parse()
    by_model = {}
    for lay in layouts:
        for m in lay.models:
            if m in by_model:
                raise ValueError(f'model {m} in two layouts')
            by_model[m] = lay
    errors = []
    for kml in sorted((ROOT / 'nui').rglob('*.kml')):
        model, buttons = kml_buttons(kml)
        lay = by_model.get(model)
        if not lay and model in TYPED_MODELS:
            continue
        if not lay:
            errors.append(f'{kml.relative_to(ROOT)}: model {model} has no layout')
            continue
        codes = [k.code for k in lay.keys]
        if len(set(codes)) != len(codes):
            errors.append(f'{lay.name}: duplicate key code')
        missing = sorted(set(buttons) - set(codes))
        controls = {PAPER_ADVANCE} if model in TOPCATS else set()
        if controls - set(codes):
            errors.append(f'{lay.name}: paper advance has no mapping')
        extra = sorted(set(codes) - set(buttons) - controls)
        if missing:
            errors.append(f'{kml.relative_to(ROOT)}: buttons without a mapping {missing}')
        if extra:
            errors.append(f'{kml.relative_to(ROOT)}: mapped keys not in KML {extra}')
        if not lay.legacy:
            lay.legacy = kml_legacy(kml)
        for k in lay.keys:
            if k.code in buttons:
                k.x, k.y = buttons[k.code]
    if errors and check_kml:
        raise SystemExit('\n'.join(errors))
    result = []
    for lay in layouts:
        table = assign(lay)
        for scheme in (0, 1):
            seen = {}
            for code, pair in table.items():
                if not pair[scheme]:
                    raise SystemExit(f'{lay.name}: key {code} unmapped in scheme {scheme}')
                for c in pair[scheme]:
                    if c in seen:
                        raise SystemExit(f'{lay.name}: {show(c)} maps {seen[c]} and {code}')
                    seen[c] = code
        result.append((lay, table))
    return result


def c_string(s):
    return '"' + ''.join(c if c not in '"\\' else '\\' + c for c in s) + '"'


def header(result, bound_models=None):
    lines = ['/* Generated by tools/keymap.py from native/keymaps.txt. Do not edit. SPDX-License-Identifier: GPL-2.0-or-later */',
             '#ifndef NP_KEYMAP_TABLE_H', '#define NP_KEYMAP_TABLE_H',
             '#include "keymap.h"', '']
    for lay, table in result:
        ident = lay.name.replace('-', '_')
        lines.append(f'static const np_keymap_key np_keymap_{ident}[] = {{')
        bound = bound_models is None or bound_models.intersection(lay.models)
        for k in reading_order(lay):
            sem, alpha = table[k.code] if bound else ([], [])
            if max(len(sem), len(alpha)) > 7:
                raise SystemExit(f'{lay.name}: key {k.code} has more than 7 host keys')
            s = ','.join(map(str, sem + [0]))
            a = ','.join(map(str, alpha + [0]))
            lines.append(f'  {{{k.code}, {c_string(k.legend)}, {k.shift or 0}, {{{s}}}, {{{a}}}, {c_string(k.label) if k.label else "NULL"}}},')
        lines.append('};')
    lines.append('static const np_keymap_layout np_keymap_layouts_table[] = {')
    for lay, table in result:
        ident = lay.name.replace('-', '_')
        lines.append(f'  {{{c_string(lay.name)}, {c_string(" ".join(lay.models))}, '
                     f'{int(lay.alpha_only)}, sizeof np_keymap_{ident} / sizeof np_keymap_{ident}[0], '
                     f'np_keymap_{ident}}},')
    lines += ['};', '', '#endif', '']
    return '\n'.join(lines)


def markdown(result):
    out = []
    for lay, table in result:
        models = ', '.join('HP-' + m.upper().replace('-EARLY', ' (early)')
                           .replace('-EXTENDED', ' Extended').replace('-192', ' (192)')
                           for m in lay.models)
        out.append(f'### {models}\n')
        shifts = [k for k in lay.keys if k.shift]
        if lay.alpha_only:
            out.append('Alphabetic only: the letters printed beside the keys.\n')
        out.append('| Key | Semantic | Alphabetic |')
        out.append('|---|---|---|')
        for k in reading_order(lay):
            sem, alpha = table[k.code]
            label = k.legend + (f' ({k.label})' if k.label and k.label != k.legend else '')
            if lay.alpha_only:
                sem = alpha
            out.append(f'| {label.replace("|", "\\|")} | {" ".join(show(c) for c in sem).replace("|", "\\|")} | '
                       f'{" ".join(show(c) for c in alpha).replace("|", "\\|")} |')
        out.append('')
    return '\n'.join(out)


def main():
    ap = argparse.ArgumentParser()
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument('--write', action='store_true')
    g.add_argument('--check', action='store_true')
    g.add_argument('--markdown', action='store_true')
    args = ap.parse_args()
    result = load()
    text = header(result)
    if args.write:
        HEADER.write_text(text, encoding='utf-8')
    elif args.check:
        if not HEADER.exists() or HEADER.read_text(encoding='utf-8') != text:
            sys.exit('native/keymap_table.h is stale: run tools/keymap.py --write')
        print(f'keymap: {len(result)} layouts, '
              f'{sum(len(lay.keys) for lay, _ in result)} keys, all KML buttons mapped')
    else:
        print(markdown(result))


if __name__ == '__main__':
    main()
