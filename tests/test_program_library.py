#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Program Library manifest and its release guard (tools/program_library.py).

    test_program_library.py [NP_PROGRAM_LIBRARY_TEST CALCULATORS [--catalog-only]]

Checks the generated manifest against pacs/programs-teenix (shipped and held
books, which listing of each program ships, notes, part numbers), that
validate() refuses a missing, stale, altered or padded library, and, given
the C test and prepared calculators, runs it on a freshly staged library.
With --catalog-only, also verify that the ROM shards' prepared library
matches the fresh staged copy."""
import copy
from functools import lru_cache
from unittest.mock import patch
import hashlib
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import program_library as pl  # noqa: E402
import teenix_books as tb  # noqa: E402

failures = 0


def check(cond, message):
    global failures
    if not cond:
        failures += 1
        print('FAIL', message)


files = pl.build()
root = ET.fromstring(files['library.xml'])
archive = pl.build(archive=True)
for entry in root.findall('./book/program'):
    name = entry.get('file')
    if entry.get('format') == 'hp75raw':
        check(files[name] == archive[name], f'{name}: native LEX bytes changed')
    else:
        data = files[name]
        check(data != archive[name] and data.isascii() and data.startswith(f"# model: {entry.get('model')}\n".encode("ascii")),
              f'{name}: canonical listing envelope')
ids = [b.get('id') for b in root]
for book in root:
    check(re.match(r'^HP[- ]\d', book.get('title')), f"model must lead the book title: {book.get('title')}")
UL = {'ul6797/' + b for b in pl.UL6797_BOOKS}
UL41 = {'ul41/' + b for b in set(pl.UL41_BOOKS) | set(pl.UL41_SPECIAL)}
VOY = {b for b in pl.VOYAGER_BOOKS if any((pl.VOYAGER / b).glob('*.txt'))}      # a Voyager book ships once it has a listing
N95_55 = {b for b, e in pl.BOOKS_95C_55.items() if any((e[3] / b).glob('*.txt'))}  # so do the 95C/55 books (225/226)
UL75 = {'ul75/' + b for b in pl.UL75_BOOKS} | {'lex75/' + b for b in pl.LEX75_BOOKS}
check(set(ids) == set(pl.BOOKS) | set(pl.HPCALC_BOOKS) | UL | UL41 | VOY | N95_55 | UL75,
      f'books {sorted(set(ids) ^ (set(pl.BOOKS) | set(pl.HPCALC_BOOKS) | UL | UL41 | VOY | N95_55 | UL75))}')
check({f'{n}.75' for b in pl.LEX75_BOOKS.values() for n, _t, _n in b[4]} ==
      {p.name for p in pl.LEX75.glob('*.75')}, 'every HP-75 LEX file is in LEX75_BOOKS')
check(set(pl.UL75_BOOKS) == {p.name for p in pl.UL75.iterdir() if p.is_dir()},
      'every HP-75 Users\' Library book folder is in UL75_BOOKS')
check({p.name for p in pl.VOYAGER.iterdir() if p.is_dir()} <= set(pl.VOYAGER_BOOKS),
      'every Voyager book folder is in VOYAGER_BOOKS')
check({q.name for d in (pl.NINE5, pl.HP55) for q in d.iterdir() if q.is_dir()} <= set(pl.BOOKS_95C_55),
      'every 95C/55 book folder is in BOOKS_95C_55')
check(set(pl.UL41_BOOKS) | set(pl.UL41_SPECIAL) == {p.name for p in pl.UL41.iterdir() if p.is_dir()},
      'every HP-41 Users\' Library book folder is in UL41_BOOKS')
check(set(pl.UL6797_BOOKS) == {p.name for p in pl.UL6797.iterdir() if p.is_dir()},
      'every Users\' Library book folder is in UL6797_BOOKS')
check(not (set(ids) & (pl.HELD | pl.HPCALC_HELD)), 'a held book ships')
check(set(pl.HPCALC_BOOKS) | pl.HPCALC_HELD == {p.name for p in pl.HPCALC.iterdir() if p.is_dir()},
      'every community book folder is either shipped or held')
check(set(pl.BOOKS) | pl.HELD == {p.name for p in pl.SOURCE.iterdir() if p.is_dir() and p.name.startswith('hp')
                                  and 'verification' not in p.name},
      'every book folder is either shipped or held')
for book, (title, part, edition) in pl.BOOKS.items():
    numbers = re.findall(r'000\d\d-\d{5}', part)
    check(book == 'hp19c29c-applications' or (numbers and all(n in tb.BOOKS[book]['book'] for n in numbers)),
          f'{book}: part {part} not in teenix_books')
    check(title and edition, f'{book}: title or edition missing')

# Which listing of each program ships: every listing except test variants,
# and HP's printed listing ("-book") in place of the dump it corrects.
for node in root:
    book = node.get('id')
    if book in UL41:
        # Every HP-41 Users' Library program keeps its path and format identifier.
        name = book[len('ul41/'):]
        shipped = {p.get('file') for p in node.findall('program')}
        expected = {f'ul41/{name}/{q.name}' for q in (pl.UL41 / name).glob('*.txt')}
        check(shipped == expected, f'{book}: shipped {sorted(shipped ^ expected)[:3]}')
        for p in node.findall('program'):
            check(p.get('format') == 'hp41' and p.get('model') in ('41cv', '41cx') and p.get('title'),
                  f"{p.get('file')}: format/model/title")
            check(p.get('size', '').isdigit() or p.get('size') is None, f"{p.get('file')}: size")
            if p.get('model') == '41cx':
                check('TIME.MOD' not in p.get('modules', '') and 'EXT-FUNS.MOD' not in p.get('modules', ''),
                      f"{p.get('file')}: a 41CX entry names a module it has built in")
        check(node.get('credit') == pl.UL41_CREDIT and node.get('title'), f'{book}: credit/title')
        continue
    if book in UL:
        # HP-67/97 Users' Library (T2): every listing of the book ships, both models'
        # (the printed one and its generated twin).
        name = book[len('ul6797/'):]
        shipped = {p.get('file') for p in node.findall('program')}
        expected = {'ul6797/' + q.relative_to(pl.UL6797).as_posix() for q in (pl.UL6797 / name).rglob('*.txt')}
        check(shipped == expected, f'{book}: shipped {sorted(shipped ^ expected)[:3]}')
        stems = {}
        for p in node.findall('program'):
            check(p.get('model') in ('67', '97') and p.get('title'), f"{p.get('file')}: title/model")
            stems.setdefault(Path(p.get('file')).name, set()).add(p.get('model'))
        check(all(m == {'67', '97'} for m in stems.values()), f'{book}: a program ships for one model only')
        check(node.get('credit') == pl.UL6797_CREDIT, f'{book}: credit')
        check(node.get('source') == f'https://literature.hpcalc.org/community/hp6797-ul-{name}.pdf', f'{book}: source')
        check(node.get('title') and node.get('part') and node.get('edition'), f'{book}: title/part/edition')
        continue
    if book.startswith('ul75/'):     # HP-75 Users' Library: BASIC programs typed in as files
        name = book[len('ul75/'):]
        title, part, edition, credit = pl.UL75_BOOKS[name]
        shipped = {p.get('file') for p in node.findall('program')}
        check(shipped == {f'ul75/{name}/{q.name}' for q in (pl.UL75 / name).glob('*.txt')}, f'{book}: shipped')
        check((node.get('title'), node.get('part'), node.get('edition'), node.get('credit')) == (title, part, edition, credit),
              f'{book}: title/part/edition/credit')
        check(node.get('source') == pl.UL75_SOURCE.get(name, f'https://literature.hpcalc.org/community/hp75-ul-{name}-en.pdf'),
              f'{book}: source')
        for p in node.findall('program'):
            source = pl.UL75 / name / Path(p.get('file')).name
            ptitle, fname, lines, _note = pl.hp75_listing(source)
            check((p.get('model'), p.get('format'), p.get('name'), p.get('title'), p.get('steps')) ==
                  ('75c', 'hp75', fname, ptitle, str(len(lines))), f"{p.get('file')}: model/format/name/lines")
            check(p.get('page') and source.with_suffix('.script').is_file(), f"{p.get('file')}: worked example")
        continue
    if book.startswith('lex75/'):    # HP-75 LEX files, loaded with Load Program
        title, part, edition, manual, entries = pl.LEX75_BOOKS[book[len('lex75/'):]]
        check((node.get('title'), node.get('part'), node.get('edition'), node.get('credit'), node.get('source')) ==
              (title, part, edition, pl.LEX75_CREDIT, manual), f'{book}: title/part/edition/credit/source')
        check([(p.get('file'), p.get('format'), p.get('name'), p.get('model')) for p in node.findall('program')] ==
              [(f'lex75/{n}.75', 'hp75raw', n, '75c') for n, _t, _n in entries], f'{book}: shipped')
        continue
    base = pl.VOYAGER if book in pl.VOYAGER_BOOKS else pl.HPCALC if book in pl.HPCALC_BOOKS else pl.SOURCE
    if book in pl.BOOKS_95C_55:
        base = pl.BOOKS_95C_55[book][3]
    shipped = {p.get('file') for p in node.findall('program')}
    expected = set()
    for path in (base / book).rglob('*.txt'):
        rel = path.relative_to(base).as_posix()
        if 'verification' in rel or pl.EXAMPLE.search(path.stem):
            continue
        if not path.stem.endswith('-book') and path.with_name(path.stem + '-book.txt').exists():
            continue
        expected.add(rel)
    check(shipped == expected, f'{book}: shipped {sorted(shipped ^ expected)[:3]}')
    for p in node.findall('program'):
        check(p.get('title') and p.get('model'), f"{p.get('file')}: title/model")
        check(p.get('credit') is None, 'credit is per book')
    if book in pl.VOYAGER_BOOKS:    # Voyager books (157): HP's own programs from the literature site at hpcalc.org
        title, part, edition, source = pl.VOYAGER_BOOKS[book]
        check(node.get('credit') == pl.VOYAGER_CREDIT, f'{book}: credit')
        check(node.get('source') == source and source.startswith('https://literature.hpcalc.org/'), f'{book}: source URL')
        check(node.get('title') == title and node.get('part') == part and node.get('edition') == edition, f'{book}: title/part/edition')
        check(all(p.get('model') in ('11c', '12c', '15c', '15c-192', '16c') for p in node.findall('program')), f'{book}: model')
        continue
    if book in pl.BOOKS_95C_55:     # the 95C/55 books (225/226): HP's programs, as printed
        title, part, edition, base, source = pl.BOOKS_95C_55[book]
        check(node.get('credit') == pl.BOOKS_95C_55_CREDIT, f'{book}: credit')
        check(node.get('source') == source and source.startswith('https://literature.hpcalc.org/'), f'{book}: source URL')
        check(node.get('title') == title and node.get('part') == part and node.get('edition') == edition, f'{book}: title/part/edition')
        check(all(p.get('model') in ('55', '95c') for p in node.findall('program')), f'{book}: model')
        continue
    if book in pl.HPCALC_BOOKS:     # community software: its author, its hpcalc.org page
        check(node.get('credit') == pl.HPCALC_BOOKS[book][3], f'{book}: credit')
        check(node.get('source') == pl.HPCALC_BOOKS[book][4], f'{book}: hpcalc.org URL')
        continue
    check(node.get('credit') == 'HP program; transcribed by Teenix', f'{book}: credit')
    check(node.get('source', '').startswith('https://www.teenix.org/'), f'{book}: archive URL')

notes = [p.find('note').text for b in root for p in b.findall('program') if p.find('note') is not None]
corrected = [n for n in notes if n.startswith("Corrected from HP's printed listing")]
check(len(corrected) == 2 * len(tb.CORRECTIONS), f'{len(corrected)} correction notes for {len(tb.CORRECTIONS)} corrections (29C and 19C)')
check(not any('Edits to' in n or 'Verified below' in n for n in notes), 'test bookkeeping in a user note')
check(sum(1 for b in root for p in b.findall('program') if p.get('file').endswith('-book.txt')) ==
      sum(1 for b in root for p in b.findall('program') if p.get('file').endswith('-book.txt') and p.find('note') is not None),
      'a -book listing without its note')
count = sum(len(b.findall('program')) for b in root)
for book, number in pl.UL6797_DIFFERS:      # shipped as printed, and the user is told
    entries = [p for b in root for p in b.findall('program') if re.match(rf'ul6797/{book}/\d\d/{number} ', p.get('file'))]
    check({p.get('model') for p in entries} == {'67', '97'}, f'{book} {number} is missing')
    check(all('book' in (p.findtext('note') or '') for p in entries), f'{book} {number}: no note on how it differs from the book')
print(f'{len(ids)} books ({len(UL)} HP-67/97 and {len(UL41)} HP-41 Users\' Library), {count} listings, {len(notes)} notes ({len(corrected)} corrections)')

def stage_translation_cases(dest):
    """Pairs with the same branch, register operands and arithmetic, plus incompatible opcodes."""
    dest.mkdir()
    manifest = ET.Element('program-library', version='1')
    book = ET.SubElement(manifest, 'book', id='translation', title='Translation fixtures',
                         part='Test', edition='Test', credit='Test', source='Test')
    cases = [
        ('67', ['31 25 11', '02', '33 00', '05', '34 00', '61', '35 22']),
        ('97', ['21 11', '2', '35 0', '5', '36 0', '-55', '24']),
        ('19c', ['25 14 00', '02', '45 .0', '05', '55 .0', '41', '25 13']),
        ('29c', ['15 13 0', '2', '23 .0', '5', '24 .0', '51', '15 12']),
        # Use bare keycodes to ensure diagnostics come from the model tables.
        ('97', ['0', '-14', '16 21 04']),
        ('67', ['0', '31 84', '35 84']),
        ('19c', ['0', '65', '16 65']),
        # HP-25C: negative X exits immediately. Nonnegative X skips the exit.
        ('25c', ['15 32', '15 41', '13 00', '24 00', '01', '51', '23 00']),
        # Different comparisons at equality, nonzero GTO, extra register,
        # different clear operation, and unverified power precision.
        ('25', ['31', '14 41', '15 51', '13 01', '24 08', '14 34', '14 03']),
        # The final false test skips the source program's explicit GTO 00.
        ('25', ['24 00', '01', '51', '23 00', '15 71', '13 00']),
        ('25', ['31', '13 0', '-00']),
        ('25', ['31', '14 51', '74']),
        ('25', ['01', '02']),
        ('25c', ['74', '73', '02']),
        ('25', ['24 00', '01', '02']),
        ('19c', ['02', '21', '03', '41', '65']),
        ('97', ['02', '-21', '03', '-55', '-14']),
        ('19c', ['16 13 02', '16 14 02', '16 15 02']),
    ]
    for i, (model, codes) in enumerate(cases):
        file = f'{i}.txt'
        text = f'model: {model}\n' + ''.join(f'{step:03}  {code}\n' for step, code in enumerate(codes, 1))
        data = text.encode()
        (dest / file).write_bytes(data)
        ET.SubElement(book, 'program', title=f'Fixture {i}', model=model, file=file,
                      steps=str(len(codes)), sha256=hashlib.sha256(data).hexdigest())
    factors = (ROOT / 'pacs/programs-95c/hp95c-applications/01 Factors.txt').read_bytes()
    (dest / 'factors.txt').write_bytes(factors)
    ET.SubElement(book, 'program', title='Factors', model='95c', file='factors.txt',
                  steps='32', sha256=hashlib.sha256(factors).hexdigest())
    path = dest / 'library.xml'
    ET.ElementTree(manifest).write(path, encoding='utf-8')
    return path


# The release guard.
# Only the staged tree changes. Build a fresh source snapshot for stage()
# and reuse it while validate() checks each corruption against that source.
with tempfile.TemporaryDirectory() as temp, patch.object(pl, 'build', lru_cache(maxsize=1)(pl.build)):
    dest = Path(temp) / 'programs'
    inv = pl.stage(dest)
    check(len(pl.validate(dest, inv)) == len(files), 'a fresh library does not validate')

    def refused(label, recorded, mutate=None):
        if mutate:
            mutate()
        try:
            pl.validate(dest, recorded)
            check(False, f'{label} accepted')
        except ValueError:
            pass

    stale = copy.deepcopy(inv)
    stale['files']['library.xml'] = '0' * 64
    refused('missing inventory', None)
    refused('stale inventory', stale)
    listing = next(p for p in dest.rglob('*.txt'))
    original = listing.read_bytes()
    refused('altered listing', inv, lambda: listing.write_bytes(original + b'\n'))
    listing.write_bytes(original)
    refused('extra file', inv, lambda: (dest / 'extra.txt').write_text('x'))
    (dest / 'extra.txt').unlink()
    check(len(pl.validate(dest, inv)) == len(files), 'restored library does not validate')

    if len(sys.argv) == 4 and sys.argv[3] == '--catalog-only':
        try:
            pl.validate(Path(sys.argv[2]).parent / 'programs', inv)
        except (ValueError, OSError) as error:
            check(False, f'prepared ROM library: {error}')

    if len(sys.argv) in (3, 4):
        run = subprocess.run([sys.argv[1], sys.argv[2], str(dest / 'library.xml'), *sys.argv[3:]],
                             capture_output=True, text=True)
        print(run.stdout.strip().splitlines()[-1] if run.stdout.strip() else run.stderr)
        check(run.returncode == 0, 'np-program-library-test:\n' + run.stdout[-2000:])

        translation = stage_translation_cases(Path(temp) / 'translation')
        run = subprocess.run([sys.argv[1], sys.argv[2], str(translation), '--translation-only'],
                             capture_output=True, text=True)
        print(run.stdout.strip().splitlines()[-1] if run.stdout.strip() else run.stderr)
        check(run.returncode == 0, 'Program Library translation:\n' + run.stdout[-3000:])

print('PASS' if not failures else f'FAIL ({failures})')
sys.exit(1 if failures else 0)
