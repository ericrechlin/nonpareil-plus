#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The error conditions of the five Voyagers on the "DM Style" dot matrix.


    dm_errors.py            write native/dm_errors.h and native/dm_errors.c
    dm_errors.py --check    fail if they differ from the sources
    dm_errors.py --list     print every error of every model and what the display shows

When the calculator shows an error, its lower line keeps "Error n" (or "Pr Error") and
the upper line shows the name of that error on that model: the text the reference gives
it (2026-11-26), verbatim, left aligned from the first
digit cell like Running and Pr Error.  The lists are tests/dm-style/errors-<model>.txt,
a line "number <TAB> condition <TAB> source <TAB> text": the condition is the error
list of the calculator's back label as it prints it (the HP-12C's label has none: its
owner's handbook), kept for reference; the text is what the display shows.

A line of words holds thirteen cells.  A period takes none (periods are between
characters): the display draws it after the character before it, as a digit's decimal
point.  A comma takes a cell.  Every text must fit the line whole: nothing is
shortened here, and a text that does not fit fails here.  Every character must be in
the font (native/dm_font.c): the list is read from that generated table, so a character
the font has not got fails here and not on the calculator.  tests/dm_errors.c keys
errors on the emulated calculators, reads the lines back and draws each text exactly.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / 'tests' / 'dm-style'
FONT = ROOT / 'native' / 'dm_font.c'
HEADER = ROOT / 'native' / 'dm_errors.h'
TABLE = ROOT / 'native' / 'dm_errors.c'
MODELS = ['10c', '11c', '12c', '15c', '16c']
COLS, PITCH, START = 84, 6, 6               # the display, a character cell, and the first digit cell a line of words starts in (native/dm_display.h)
CELLS = (COLS - START) // PITCH             # what a line of words holds: thirteen cells, as Running and Pr Error are placed
COMBINING = {0x302, 0x304}                 # a hat or a bar over the letter before: no cell of its own
AFTER_X_OVER_Y = {0x2093}                  # the subscript x of the legend "∫ʸₓ": no cell of its own
X_OVER_Y = 0x02b8
PERIOD = '.'                               # takes no cell after another character: it goes with the cell before
ELLIPSIS = '\u2026'


class Fail(SystemExit):
    pass


def font_codepoints():
    """Every Unicode character the font has a glyph for, from its generated table."""
    text = FONT.read_text(encoding='utf-8')
    table = text[text.index('np_dm_characters[] = {'):]
    found = {int(cp, 16) for cp in re.findall(r'\{(0x[0-9a-f]+), NP_DM_[A-Z_0-9]+\}', table)}
    found.add(0x20)                      # a space has no glyph: np_dm_text_cells gives it a blank cell
    return found


def cells(text):
    """The characters of a text that take a cell of a line, as np_dm_text_cells counts them."""
    out = []
    previous = 0
    for char in text:
        codepoint = ord(char)
        if codepoint in COMBINING or codepoint in AFTER_X_OVER_Y and previous == X_OVER_Y:
            out[-1] += char                # it belongs to the cell of the character before
            continue
        if char == PERIOD and out:
            out[-1] += char                # it belongs to the cell of the character before
            continue
        out.append(char)
        previous = codepoint
    return out


def read(model, codepoints):
    """[(number, condition, text)] of a model: number -1 is Pr Error, the condition the
    reference transcription, the text what the display shows."""
    path = FIXTURES / f'errors-{model}.txt'
    rows, seen = [], set()
    for n, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        if not line or line.startswith('#'):
            continue
        fields = line.split('\t')
        if len(fields) != 4 or fields[2] not in ('label', 'handbook') or \
                fields[0] != 'Pr' and not (fields[0].isdigit() and 0 <= int(fields[0]) <= 11):
            raise Fail(f'{path.name}:{n}: "number, condition, label|handbook, text": {line!r}')
        number, condition, _, text = fields
        number = -1 if number == 'Pr' else int(number)
        if number in seen:
            raise Fail(f'{path.name}:{n}: error {fields[0]} twice')
        seen.add(number)
        if not text or text != text.strip() or '  ' in text:
            raise Fail(f'{path.name}:{n}: "{text}" is empty, or has a space at an end or two together')
        for char in text:
            if ord(char) not in codepoints:
                raise Fail(f'{path.name}:{n}: "{text}" has {char!r}, which the font has not got')
        if len(cells(text)) > CELLS:
            raise Fail(f'{path.name}:{n}: "{text}" takes {len(cells(text))} cells, and a line from the first '
                       f'digit cell holds {CELLS}: it cannot be shown whole')
        rows.append((number, condition, text))
    return rows


def c_string(text):
    return '"' + text.replace('\\', '\\\\').replace('"', '\\"') + '"'


def header(tables):
    lines = [
        '/* Generated by tools/dm_errors.py; do not edit. SPDX-License-Identifier: GPL-2.0-or-later */',
        '#ifndef NP_DM_ERRORS_H', '#define NP_DM_ERRORS_H',
        '/* The error conditions of the Voyagers for the "DM Style" dot matrix',
        ' * display: an entry is {number, text}.  The number is the one the calculator\'s',
        ' * display shows after "Error", -1 for "Pr Error"; the text is what the upper line',
        ' * shows over it: the name the reference gives the error,',
        ' * verbatim, UTF-8 in the characters of native/dm_font.h, at most',
        ' * thirteen cells from the first digit cell, a period taking none. */',
        '#include "dm_display.h"',
        'typedef struct { int number; const char *text; } np_dm_error;',
        'typedef struct { size_t count; const np_dm_error *error; } np_dm_error_table;',
        'extern const np_dm_error_table np_dm_errors[5];   /* 10C, 11C, 12C, 15C, 16C */',
        '/* The text of an error of a model (number -1: Pr Error); NULL if its table has it not. */',
        'const char *np_dm_error_text(np_dm_model model, int number);',
        '#endif', '']
    return '\n'.join(lines)


def source(tables):
    lines = ['/* Generated by tools/dm_errors.py; do not edit. SPDX-License-Identifier: GPL-2.0-or-later */', '#include "dm_errors.h"', '#include <stddef.h>', '']
    for model in MODELS:
        lines += [f'/* {model.upper()}: {len(tables[model])} errors */',
                  'static const np_dm_error errors_' + model.replace('-', '_') + '[] = {']
        lines += [f'    {{{number}, {c_string(text)}}},' for number, _, text in tables[model]]
        lines.append('};')
    lines.append('const np_dm_error_table np_dm_errors[5] = {')
    lines += [f'    {{{len(tables[model])}, errors_{model.replace("-", "_")}}},' for model in MODELS]
    lines += ['};', '',
              'const char *np_dm_error_text(np_dm_model model, int number) {',
              '  if (model <= NP_DM_MODEL_NONE || model > NP_DM_16C)',
              '    return NULL;',
              '  const np_dm_error_table *table = &np_dm_errors[model - 1];',
              '  for (size_t i = 0; i < table->count; i++)',
              '    if (table->error[i].number == number)',
              '      return table->error[i].text;',
              '  return NULL;', '}', '']
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--list', action='store_true')
    args = parser.parse_args()
    codepoints = font_codepoints()
    tables = {model: read(model, codepoints) for model in MODELS}
    if args.list:
        for model in MODELS:
            print(f'\n=== {model.upper()}: {len(tables[model])} errors')
            for number, condition, text in tables[model]:
                print(f'{"Pr" if number < 0 else number:>3}  {text:<16} {len(cells(text)):2d} cells  {condition}')
    want = {HEADER: header(tables), TABLE: source(tables)}
    if args.check:
        bad = 0
        for path, content in want.items():
            if not path.is_file() or path.read_text() != content:
                print(f'FAIL {path.relative_to(ROOT)} differs; run tools/dm_errors.py')
                bad += 1
        print('dm-errors-table: PASS' if not bad else f'dm-errors-table: {bad} failure(s)')
        return 1 if bad else 0
    for path, content in want.items():
        path.write_text(content, encoding='utf-8')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except Fail as e:
        sys.exit(f'dm_errors.py: {e}')
