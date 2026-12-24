#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-67/97 and HP-19C/29C ROM keycode tables.

    hp6797_keycodes.py check NP_HP6797_KEYCODES MODEL1.kml MODEL2.kml [--pair 67-97|19c-29c]
        regenerate the table from the two ROMs (tests/hp6797_keycodes.c) and
        require the committed one to be identical
    hp6797_keycodes.py header [--check]
        generate or verify the runtime header from the same checked table
    hp6797_keycodes.py translate LISTING --to 67|97 [--out FILE]
        rewrite a program-loader listing (native/program_loader.h) for the other
        model: each step's keycodes become the other model's keycodes for the
        same program-memory byte

The Users' Library books print each program as written on an HP-67 or an
HP-97 ("A number at the top of the Program Listing indicates on which
calculator the program was written"); the two keyboards differ, the stored
program does not. The table joins the two on that stored byte, so a
translated listing stores exactly what the printed one stores; the program
loader then verifies every step on the target model's own display.
"""
import argparse
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TABLE = ROOT / 'pacs/manual-transcription/hp67-hp97-keycodes.tsv'
MODELS = ('67', '97')
HP19C29C_TABLE = ROOT / 'pacs/manual-transcription/hp19c-hp29c-keycodes.tsv'
PAIRS = {'67-97': (TABLE, MODELS), '19c-29c': (HP19C29C_TABLE, ('19c', '29c'))}
HEADER = ROOT / 'native/program_translation_codes.h'


def norm(codes):
    """'21 00' and '21 0' are the same keys: compare codes as numbers."""
    return ' '.join(t if t.startswith('.') else str(int(t)) for t in codes.split())


def load(path=TABLE, models=MODELS):
    """{model: {normalized codes: byte}}, {byte: {model: codes as shown}}."""
    by_codes, by_byte = {m: {} for m in models}, {}
    for line in Path(path).read_text(encoding='utf-8').splitlines():
        if not line or line.startswith('#'):
            continue
        byte, first, second = line.split('\t')
        by_byte[byte] = {}
        for model, codes in zip(models, (first, second)):
            if codes != '-':
                normalized = norm(codes)
                if normalized in by_codes[model]:
                    raise ValueError(f'HP-{model} keycodes {codes} have more than one opcode')
                by_codes[model][normalized] = byte
                by_byte[byte][model] = codes
    return by_codes, by_byte


def translate(text, to):
    by_codes, by_byte = load()
    source = '97' if to == '67' else '67'
    out, problems = [], []
    step_re = re.compile(r'^(\s*)(\d{1,3})(\s+)(.*?)\s*$')
    model_seen = False
    for n, line in enumerate(text.splitlines(), 1):
        stripped = line.split('#', 1)[0].strip()
        if not stripped:
            out.append(line)
            continue
        if re.match(r'^model\s*:', stripped):
            if stripped.split(':', 1)[1].strip().lower() != source:
                raise SystemExit(f'line {n}: the listing is not for the HP-{source}')
            out.append(f'model: {to}')
            model_seen = True
            continue
        if re.match(r'^(title|source)\s*:', stripped):
            out.append(line)
            continue
        m = step_re.match(stripped)
        if not m:
            raise SystemExit(f'line {n}: not a step: {line!r}')
        number, rest = m.group(2), m.group(4)
        # The keycodes follow the last gap of two or more spaces when they all look
        # like codes (as the loader reads them: "RCL 6  36 06"); otherwise they are
        # the trailing code-like tokens.
        parts = re.split(r'\s{2,}', rest)
        if len(parts) > 1 and all(re.fullmatch(r'-?\d{1,2}', t) for t in parts[-1].split()):
            codes = parts[-1]
        else:
            tokens = rest.split()
            k = len(tokens)
            while k and re.fullmatch(r'-?\d{1,2}', tokens[k - 1]):
                k -= 1
            codes = ' '.join(tokens[k:])
        if not codes:
            raise SystemExit(f'line {n}: no keycodes')
        byte = by_codes[source].get(norm(codes))
        if byte is None:
            problems.append(f'line {n}: HP-{source} keycodes {codes} are not an instruction')
            continue
        target = by_byte[byte].get(to)
        if target is None:
            problems.append(f'line {n}: {codes} (byte {byte}) has no HP-{to} key sequence')
            continue
        out.append(f'{number}  {target}')
    if not model_seen:
        raise SystemExit('the listing has no "model:" line')
    if problems:
        raise SystemExit('\n'.join(problems))
    return '\n'.join(out) + '\n'


def runtime_header():
    out = ['/* SPDX-License-Identifier: GPL-2.0-or-later */',
           '/* Generated from the ROM tables by tools/hp6797_keycodes.py header. */']
    for path, models in PAIRS.values():
        _, by_byte = load(path, models)
        out.append(f'static const char *const hp{"_".join(models)}_codes[256][2] = {{')
        for byte, row in by_byte.items():
            codes = ', '.join(f'"{norm(row[m])}"' if m in row else 'NULL'
                              for m in models)
            out.append(f'  [0x{byte}] = {{{codes}}},')
        out.append('};')
    return '\n'.join(out) + '\n'


def sweep(binary, model, kml, column):
    run = subprocess.run([binary, '--model', model, kml], capture_output=True, text=True)
    if run.returncode:
        raise ValueError(f'HP-{model} sweep failed ({run.returncode}): {run.stderr.strip()}')
    header, *lines = run.stdout.splitlines()
    entries = {}
    for line in lines:
        byte, first, second = line.split('\t')
        present, missing = (first, second) if column == 0 else (second, first)
        if byte in entries or missing != '-' or present in ('-', ''):
            raise ValueError(f'HP-{model} sweep returned an invalid row: {line}')
        entries[byte] = present
    return header, entries


def check(binary, kml1, kml2, pair):
    path, models = PAIRS[pair]
    # The searches have independent ROMs and simulator state. Keep the
    # original keystrokes and timing in each process and join by stored byte.
    try:
        with ThreadPoolExecutor(max_workers=2) as pool:
            first = pool.submit(sweep, binary, models[0], kml1, 0)
            second = pool.submit(sweep, binary, models[1], kml2, 1)
            header, first_codes = first.result()
            second_header, second_codes = second.result()
        if header != second_header:
            raise ValueError('The two ROM sweeps returned different table headers')
    except (OSError, ValueError) as error:
        print(f'FAIL: {error}', file=sys.stderr)
        return 1
    rows = sorted(first_codes.keys() | second_codes.keys())
    got = header + '\n' + ''.join(
        f"{byte}\t{first_codes.get(byte, '-')}\t{second_codes.get(byte, '-')}\n" for byte in rows)
    want = path.read_text(encoding='utf-8')
    if got != want:
        import difflib
        sys.stdout.writelines(difflib.unified_diff(want.splitlines(True), got.splitlines(True),
                                                   str(path.relative_to(ROOT)), 'regenerated'))
        print(f'FAIL: {path.relative_to(ROOT)} differs from what the ROMs give (regenerate it)')
        return 1
    rows = sum(1 for l in want.splitlines() if l and not l.startswith('#'))
    print(f'PASS: {rows} instructions, the committed table is what the two ROMs give')
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    c = sub.add_parser('check')
    c.add_argument('binary'); c.add_argument('kml1'); c.add_argument('kml2')
    c.add_argument('--pair', choices=PAIRS, default='67-97')
    h = sub.add_parser('header')
    h.add_argument('--check', action='store_true')
    t = sub.add_parser('translate')
    t.add_argument('listing', type=Path); t.add_argument('--to', choices=MODELS, required=True)
    t.add_argument('--out', type=Path)
    a = ap.parse_args()
    if a.cmd == 'check':
        if HEADER.read_text(encoding='utf-8') != runtime_header():
            raise SystemExit(f'{HEADER} is stale, run tools/hp6797_keycodes.py header')
        return check(a.binary, a.kml1, a.kml2, a.pair)
    if a.cmd == 'header':
        expected = runtime_header()
        if a.check:
            if HEADER.read_text(encoding='utf-8') != expected:
                raise SystemExit(f'{HEADER} is stale, run tools/hp6797_keycodes.py header')
        else:
            HEADER.write_text(expected, encoding='utf-8')
        return 0
    text = translate(a.listing.read_text(encoding='utf-8'), a.to)
    if a.out:
        a.out.write_text(text, encoding='utf-8')
    else:
        sys.stdout.write(text)
    return 0


if __name__ == '__main__':
    sys.exit(main())
