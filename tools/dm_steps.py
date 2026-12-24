#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The names of the program steps of the five Voyagers on the "DM Style" dot matrix.


    dm_steps.py            write native/dm_steps.h and native/dm_steps.c
    dm_steps.py --check    fail if they differ from the sources
    dm_steps.py --list     print every keycode each model stores and its name

In PRGM mode the calculator's lower line shows the step as its own LCD does: the line
number, a dash and the keycodes.  The upper line shows the name of the step, right
aligned, in Eric Rechlin's pixel font (tools/dm_font.py).  The names are built here
from

  * the key legends of tests/hp10c-keyboard-legends.tsv ... hp16c-keyboard-legends.tsv,
    each transcribed from the keyboard figure of the model's owner's handbook, with
    the font's characters where the legend has them (x̄, x̂, ŷ, the x↕y arrow, the
    superscripts, ₀ and ⱼ, ÷ and ×, ∫), and
  * the keycodes each model stores: tests/dm-style/steps-<model>.txt, a line
    "keys <TAB> keycodes <TAB> test legend" for every key sequence its ROM keeps as one program step,
    with the keycodes as its display shows them (a token a key: a digit, a letter of
    the 16C, two digits, or ".n"; tokens separated by spaces).

A name is the legend of the key and what follows a prefix key after it.  A shifted key's
name is the legend under that shift, after the shift itself (f DIM B, g x̄), as Program
Memory writes it; so is one shifted after STO or RCL (RCL g 12×).  As the handbooks
write them: STO 5, STO ÷ 5, STO .5,
LBL A, GTO .5, HYP SIN, TEST 6, MATRIX 5, RCL MATRIX A, STO g A (a matrix element of
the 15C).  The bracket word CLEAR goes before the legend it spans (CLEAR Σ, CLEAR
PRGM).  The display format keys of the 12C (f 0 ... f 9), which have no legend, are
FIX 0 ... FIX 9.  tests/dm_steps.c keys every keycode of every model into the
emulated calculator and reads its name back.
"""
import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / 'tests' / 'dm-style'
HEADER = ROOT / 'native' / 'dm_steps.h'
TABLE = ROOT / 'native' / 'dm_steps.c'
MODELS = ['10c', '11c', '12c', '15c', '16c']

# How the legend tables spell what the font draws otherwise.
SPELLING = {'x≷': 'x↕', 'Re≷': 'Re↕', 'x↔': 'x↕', '’': "'", '·': '.'}
DIGITS = '0123456789'
def digit(token):
    """A token that is one digit: the keycode of a digit key."""
    return len(token) == 1 and token in DIGITS
DIGIT_KEYS = {'0': 47, '1': 37, '2': 38, '3': 39, '4': 27, '5': 28, '6': 29, '7': 17, '8': 18, '9': 19}
LETTERS = 'ABCDEF'                 # the 16C's letter keys, keycodes 11-16
OPERATORS = {'10': '÷', '20': '×', '30': '−', '40': '+'}
TRIG = {'23': 'SIN', '24': 'COS', '25': 'TAN'}
SHIFTS = {'42': 'f', '43': 'g'}     # the shift keys, on every Voyager
# The characters beyond ASCII the names use: each a glyph of the font (tools/dm_font.py).
FONT_CHARACTERS = set('²ˣ⁻¹πΔΣ∫≠≥≤↓↑′÷×̂̄→←₀ⱼ…√ʸₓ↕−ŷ◀▶')


class Fail(SystemExit):
    pass


def spell(legend):
    for old, new in SPELLING.items():
        legend = legend.replace(old, new)
    return legend


def legends(model):
    """{keycode: [main, f, g]} of a model, its legends in the font's characters (None: none)."""
    keys, brackets = {}, []
    for line in (ROOT / 'tests' / f'hp{model}-keyboard-legends.tsv').read_text(encoding='utf-8').splitlines():
        if not line or line.startswith('#'):
            continue
        fields = line.split('\t')
        if fields[0] == 'bracket':
            brackets.append((fields[1], int(fields[2]), int(fields[3])))
            continue
        keys[int(fields[0])] = [None if f == '-' else spell(f) for f in fields[1:4]]
    for label, first, last in brackets:      # a bracket's word is part of the name of the
        if label not in ('CLEAR', 'SHOW'):   # functions it spans (CLEAR PRGM, SHOW HEX); the
            continue                         # 12C's BOND and DEPRECIATION only group them
        for code in range(first, last + 1):
            keys[code][1] = f'{label} {keys[code][1] or keys[code][0]}'
    if model == '16c':
        keys[44][2], keys[45][2] = '◀', '▶'  # the window keys, distinct from comparisons
    if model != '12c':                       # ENTER↑ on every Voyager but the 12C
        keys[36][0] = 'ENTER↑'
    else:                                    # f . selects scientific notation (Owner's Handbook, p. 83)
        keys[48][1] = 'SCI'
    return keys


def survey(model):
    """[(keys typed, keycodes shown)]: every step the model stores, from the fixture."""
    path = FIXTURES / f'steps-{model}.txt'
    rows, seen = [], set()
    for line in path.read_text(encoding='utf-8').splitlines():
        if not line or line.startswith('#'):
            continue
        typed, shown, _expected_legend = line.split('\t')
        if not canonical(shown) or shown in seen:
            raise Fail(f'{path.name}: the keycodes "{shown}" are not in canonical form or twice')
        seen.add(shown)
        rows.append((typed, shown))
    return rows


def canonical(shown):
    """Whether a keycode string is as np_dm_step_codes writes it: tokens of digits, letters
    and ".n" (the point a token of its own), one space between, none at either end."""
    if not shown.strip() or shown != shown.strip() or '  ' in shown:
        return False
    for token in shown.split():
        if not (token[0] == '.' and len(token) == 2 and (token[1] in DIGITS or token[1] in LETTERS) or
                all(c in DIGITS or c in LETTERS for c in token)):
            return False
        if '.' in token[1:]:
            return False
    return True



def key_of_token(model, token):
    """The keycode of a one-character token: a digit key, or a letter key of the 16C."""
    if digit(token):
        return DIGIT_KEYS[token]
    if model == '16c' and token in LETTERS:
        return 11 + LETTERS.index(token)
    return int(token)


def argument(model, token, keys, context=''):
    """A keycode after a prefix or a shifted key, as the handbooks write it."""
    if context == 'line':
        return token                            # two-digit 12C address, even when it is a keycode
    if model in ('11c', '15c') and token in ('11', '12', '13', '14', '15'):
        return 'ABCDE'[int(token) - 11]         # a label letter
    if model == '12c' and token in ('11', '12', '13', '14', '15') and context != 'line':
        return keys[int(token)][0]              # n, i, PV, PMT, FV
    if token[0] == '.' or digit(token) or model == '16c' and token in LETTERS:
        return token                            # .n, a register or flag number, a letter
    if context == 'trig' and token in TRIG:
        return TRIG[token]
    if token in ('24', '25') and model in ('11c', '15c') or token in ('31', '32') and model == '16c':
        return '(i)' if token in ('24', '31') else 'I'   # the index register, directly or indirect
    if token.isdigit() and int(token) in keys and keys[int(token)][0]:
        return keys[int(token)][0]
    raise Fail(f'{model}: no name for the keycode {token}')


def arguments(model, tokens, keys, context=''):
    """The keycodes after a prefix, a space between; the decimal point key and the digit
    after it are one register name, .n."""
    out, n = [], 0
    while n < len(tokens):
        if tokens[n] == '48' and n + 1 < len(tokens) and (digit(tokens[n + 1]) or tokens[n + 1] in LETTERS):
            out.append('.' + tokens[n + 1])
            n += 2
        else:
            out.append(argument(model, tokens[n], keys, context))
            n += 1
    return ' '.join(out)


def name(model, tokens, keys):
    """The name of a step from the keycodes its display shows."""
    head = tokens[0]
    if head in ('42', '43'):                   # a shifted key, and what follows it
        if len(tokens) < 2:
            raise Fail(f'{model}: {tokens}: a shift key alone')
        shift = 1 if head == '42' else 2
        legend = keys[key_of_token(model, tokens[1])][shift]
        if legend is None:
            if model == '12c' and shift == 1 and digit(tokens[1]):
                return f'f FIX {tokens[1]}'   # f 0 ... f 9 of the 12C: the display format
            else:
                raise Fail(f'{model}: {tokens}: no shifted legend')
        context = 'trig' if legend in ('HYP', 'HYP⁻¹') else 'line' if model == '12c' and legend == 'GTO' else ''
        legend = f'{SHIFTS[head]} {legend}'
        return legend + (f' {arguments(model, tokens[2:], keys, context)}' if tokens[2:] else '')
    if head in ('44', '45'):                   # STO, RCL
        legend, rest = keys[int(head)][0], tokens[1:]
        if not rest:
            return legend
        if rest[0] in OPERATORS:               # STO ÷ 5, STO + .5
            return legend + ' ' + OPERATORS[rest[0]] + (f' {arguments(model, rest[1:], keys)}' if rest[1:] else '')
        if rest[0] in ('42', '43'):            # a shift after STO or RCL
            if len(rest) < 2:
                raise Fail(f'{model}: {tokens}: a shift without a key')
            shift = 1 if rest[0] == '42' else 2
            if model == '15c':                 # STO g A, STO g (i): a matrix element
                return legend + ' g ' + arguments(model, rest[1:], keys)
            return f'{legend} {SHIFTS[rest[0]]} {keys[key_of_token(model, rest[1])][shift]}'   # RCL g 12× of the 12C
        if model in ('11c', '15c') and rest[0] in ('16', '23', '26', '36'):
            # STO MATRIX A, RCL DIM A, STO RESULT, STO RAN#
            return legend + ' ' + keys[int(rest[0])][1] + (f' {arguments(model, rest[1:], keys)}' if rest[1:] else '')
        return legend + ' ' + arguments(model, rest, keys)
    if head == '22' or model == '16c' and head == '21' or model in ('11c', '15c') and head == '32':
        legend, rest = keys[int(head)][0], tokens[1:]       # GTO, GSB
        if not rest:
            return legend
        if model == '10c':                     # GTO 05: a two-digit line number
            return f'{legend} {rest[0]}'
        return legend + ' ' + arguments(model, rest, keys, 'line' if model == '12c' else '')
    if len(tokens) == 1:
        return tokens[0] if digit(head) else keys[key_of_token(model, head)][0]
    raise Fail(f'{model}: {tokens}: not a step the tables know')


def table(model):
    """{keycodes: name} of a model, its steps sorted by keycodes (the order of strcmp)."""
    keys = legends(model)
    out = {}
    for typed, shown in survey(model):
        out[shown] = name(model, shown.split(), keys)
    return {codes: out[codes] for codes in sorted(out)}


def c_string(text):
    for char in text:
        if ord(char) > 0x7e and char not in FONT_CHARACTERS:
            raise Fail(f'"{text}" has {char!r}, which the font has not got')
    return '"' + text.replace('\\', '\\\\').replace('"', '\\"') + '"'


def header(tables):
    return '\n'.join([
        "/* Generated by tools/dm_steps.py; do not edit. SPDX-License-Identifier: GPL-2.0-or-later */",
        '#ifndef NP_DM_STEPS_H', '#define NP_DM_STEPS_H',
        '/* The names of the program steps of the Voyagers for the "DM Style" dot matrix',
        ' * display: a step is {keycodes, name}.  The keycodes are as the',
        " * calculator's display shows them after the line number and its dash, tokens",
        ' * separated by one space; the name is UTF-8 in the characters of native/dm_font.h.',
        ' * Each table is sorted by the keycodes, in the order of strcmp. */',
        '#include <stddef.h>',
        'typedef struct { const char *codes; const char *name; } np_dm_step;',
        'typedef struct { size_t count; const np_dm_step *step; } np_dm_step_table;',
        'extern const np_dm_step_table np_dm_steps[5];   /* 10C, 11C, 12C, 15C, 16C */',
        '#endif', ''])


def source(tables):
    lines = ["/* Generated by tools/dm_steps.py; do not edit. SPDX-License-Identifier: GPL-2.0-or-later */", '#include "dm_steps.h"', '']
    for model in MODELS:
        lines += [f'/* {model.upper()}: {len(tables[model])} steps */',
                  'static const np_dm_step steps_' + model.replace('-', '_') + '[] = {']
        lines += [f'    {{{c_string(codes)}, {c_string(tables[model][codes])}}},' for codes in tables[model]]
        lines.append('};')
    lines.append('const np_dm_step_table np_dm_steps[5] = {')
    lines += [f'    {{{len(tables[model])}, steps_{model.replace("-", "_")}}},' for model in MODELS]
    lines += ['};', '']
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--list', action='store_true')
    args = parser.parse_args()
    tables = {model: table(model) for model in MODELS}
    if args.list:
        for model in MODELS:
            print(f'\n=== {model.upper()}: {len(tables[model])} steps')
            for codes, mnemonic in tables[model].items():
                print(f'{codes:14} {mnemonic}')
    want = {HEADER: header(tables), TABLE: source(tables)}
    if args.check:
        bad = 0
        for path, content in want.items():
            if not path.is_file() or path.read_text() != content:
                print(f'FAIL {path.relative_to(ROOT)} differs; run tools/dm_steps.py')
                bad += 1
        print('dm-steps-table: PASS' if not bad else f'dm-steps-table: {bad} failure(s)')
        return 1 if bad else 0
    for path, content in want.items():
        path.write_text(content)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except Fail as e:
        sys.exit(f'dm_steps.py: {e}')
