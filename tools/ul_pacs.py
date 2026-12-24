#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-67/97 Users' Library Solutions books as card collections (#125).

Every listing under pacs/programs-ul-6797/<book>/97 is keyed into the stock HP-97 ROM (np-stamp-card), its
worked-example script is run, the card is written through the ROM, and the written card is read back into a
fresh HP-97 and a fresh HP-67 and the examples run again there. Each book is a collection, pacs/cards-hp67-97-ul-<book>,
holding one pac (id "ul-<book>", name "Users' Library Solutions: <printed title>"), in the sides that tools/ul_cards.py
build names in pacs/card-vector/cards-hp67-97-ul-<book>.cards (the hand-label cards).

    ul_pacs.py build [BOOK...]     listings, example scripts, scenarios, ROM-written card XML (an existing card is
                                   kept; delete it to stamp again), manifest.xml, provenance.json, README.md
    ul_pacs.py manifest            only the manifests, provenance and READMEs (the cards on disk)
    ul_pacs.py check               manifests/provenance/READMEs are current; every card is as its listing says
    ul_pacs.py verify [BOOK...]    np-stamp-card --verify of every card on both models (slow)

Verify accepts --stamp PATH (default build/native-small/np-stamp-card) and needs
build/stamp-calculators/{67,97}/*.kml.
"""
import concurrent.futures
import functools
import hashlib
import json
import re
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import pac_collection  # noqa: E402
import ul_cards  # noqa: E402

BOOKS = ROOT / 'pacs/programs-ul-6797'
MANUALS = ROOT / 'pacs/manuals-ul-6797'
STAMP = ROOT / 'build/native-small/np-stamp-card'
KML = {m: ROOT / f'build/stamp-calculators/{m}/{m}.kml' for m in ('67', '97')}
PAC_NAME = "Users' Library Solutions: "

# SET STATUS the printed form does not say: the power-on state of the HP-67/97 (DEG, FIX 2, flags clear).
POWER_ON = {'angle': 'DEG', 'format': 'FIX', 'digits': 2, 'flags_on': []}

# Reviewed against the book's form where the free-text note of the listing does not parse (or parses wrongly).
STATUS_OVERRIDES = {
    # 'book/NN': ({fields}, 'why'),
}


def pac_id(book):
    return 'ul-' + book


def printed_title(book):
    titles = set()
    for f in sorted((BOOKS / book / '97').glob('*.txt')):
        m = re.search(r"^source: HP-67/97 Users' Library Solutions: (.*?),? (?:program|programs|page|pages|PDF)\b",
                      f.read_text(encoding='utf-8'), re.M)
        titles.add(m.group(1) if m else None)
    assert len(titles) == 1 and None not in titles, (book, titles)
    return titles.pop()


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def listing_files(book):
    """{NN: Path} of the book's HP-97 listings."""
    out = {}
    for f in sorted((BOOKS / book / '97').glob('*.txt')):
        m = re.match(r'(\d{2}[a-z]?)\s', f.name)
        out[m.group(1)] = f
    return out


def status_of(text):
    """The SET STATUS the listing's note records, as a dict (unmarked fields: the power-on state)."""
    note = next((l for l in text.splitlines() if l.startswith('# SET STATUS')), '')
    body = note.split(':', 1)[1] if ':' in note else ''
    status = dict(POWER_ON)
    status['flags_on'] = []
    m = re.search(r'\b(GRAD|RAD|DEG)\b', body)
    if m:
        status['angle'] = m.group(1)
    m = re.search(r'\b(FIX|SCI|ENG)\b(?:[ ,]*(?:n\s*=\s*)?(\d))?', body)
    if m:
        status['format'] = m.group(1)
        if m.group(2):
            status['digits'] = int(m.group(2))
    on = set()
    if re.search(r'flags? 0-3 in the ON column', body):
        on |= {0, 1, 2, 3}
    for m in re.finditer(r'flags?\s+([0-3](?:\s*(?:,|and|-)\s*[0-3])*)\s+on\b', body):
        nums = re.findall(r'[0-3]', m.group(1))
        if '-' in m.group(1):
            on |= set(range(int(nums[0]), int(nums[-1]) + 1))
        else:
            on |= {int(n) for n in nums}
    status['flags_on'] = sorted(on)
    return status


def listing_text(book, nn, path):
    """The np-stamp-card listing ("NNN: codes") of the program, and its step count."""
    lines = []
    for line in path.read_text(encoding='utf-8').splitlines():
        m = re.match(r'(\d{3})\s+(.*)$', line)
        if not m:
            continue
        body = re.sub(r'(?<=\d)-(?=\d)', ' -', m.group(2).split('#', 1)[0]).rstrip()
        entry = re.split(r'\s{2,}', body)[-1]
        if not re.fullmatch(r'-?\d+(?:\s+-?\d+)*', entry):
            raise ValueError(f'{path.name}: step {m.group(1)} has no key codes: {line!r}')
        lines.append(f'{m.group(1)}: ' + entry)
    return '\n'.join(lines) + '\n', len(lines)


def example_scripts(book, nn, path):
    """{model: script text} for the program, from the book's own worked-example scripts. A script that loads
    another program or reads a card is cut before that line (the card being stamped is the only program).
    Returns {} when there is none that checks anything."""
    out = {}
    for model in ('67', '97'):
        f = BOOKS / book / model / (path.stem + '.script')
        if not f.is_file():
            return {}
        keep = []
        for line in f.read_text(encoding='utf-8').splitlines():
            if re.match(r'(load|card|data):', line):
                break
            keep.append(line)
        # cut after the last line that checks something
        while keep and not re.search(r'=>|^print:', keep[-1]):
            keep.pop()
        if not keep or not any('=>' in l or l.startswith('print:') for l in keep):
            return {}
        out[model] = '\n'.join(keep) + '\n'
    return out


def trailer(status):
    lines = ['# Restore the SET STATUS of the form before the ROM records it on the card.', 'key CLX',
             f"{status['format'].lower()} {status['digits']}", f"key {status['angle']}"]
    for f in range(4):
        lines.append(('setflag' if f in status['flags_on'] else 'clearflag') + f' {f}')
    return '\n'.join(lines) + '\n'


def trivial_example(status):
    zero = '0.' + '0' * status['digits'] if status['digits'] else '0.'
    if status['format'] != 'FIX':
        zero += '00'                     # SCI and ENG show the exponent
    return f"# No worked-example script for this program: the display after clearing, in the status below.\nkey CLX\n{status['format'].lower()} {status['digits']}\nexpect {zero}\n"


def collection_dir(index):
    return ROOT / 'pacs' / ul_cards.collection_name(index)


def side_count(steps):
    return max(1, -(-steps // ul_cards.STEPS_PER_SIDE))


def run(cmd, timeout=900):
    return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, timeout=timeout)


def prepare(book, nn, path, directory):
    """Write the program's listing, scenario and script copies; return (steps, status, scripted)."""
    stem = f'{book}-{nn}'
    text = path.read_text(encoding='utf-8')
    status = status_of(text)
    key = f'{book}/{nn}'
    if key in STATUS_OVERRIDES:
        status.update(STATUS_OVERRIDES[key][0])
    listing, steps = listing_text(book, nn, path)
    (directory / f'{stem}.listing').write_text(listing, encoding='utf-8')
    scripts = example_scripts(book, nn, path)
    for model in ('67', '97'):
        target = directory / f'{stem}.{model}.script'
        if scripts:
            target.write_text(scripts[model], encoding='utf-8')
        elif target.exists():
            target.unlink()
    (directory / f'{stem}.examples').write_text(
        (f'script {stem}\n' + trailer(status)) if scripts else (trivial_example(status) + trailer(status)), encoding='utf-8')
    return steps, status, bool(scripts)


def stamp(book, nn, directory):
    """Key, example, write and reload the card; the sides are <book>-<NN>-1.xml and -2.xml."""
    stem = f'{book}-{nn}'
    side1, side2 = directory / f'{stem}-1.xml', directory / f'{stem}-2.xml'
    if side1.exists():
        return None
    out = directory / f'{stem}.xml'
    result = run([STAMP, KML['97'], directory / f'{stem}.listing', directory / f'{stem}.examples', out, KML['67']])
    if result.returncode:
        for p in (out, Path(str(out) + '.side2.xml')):
            if p.exists():
                p.unlink()
        return result.stderr
    out.rename(side1)
    second = Path(str(out) + '.side2.xml')
    if second.exists():
        second.rename(side2)
    return None


def scenario_job(job):
    book, nn, path, directory = job
    if (directory / f'{book}-{nn}-1.xml').exists():
        return book, nn, None, None, None, None          # stamped already: its files stay as they are
    try:
        steps, status, scripted = prepare(book, nn, path, directory)
    except Exception as error:      # noqa: BLE001
        return book, nn, None, None, False, f'{error}'
    failure = stamp(book, nn, directory)
    if failure and scripted:
        # The script does not run on a card of its own: fall back to the bare display check and say so.
        (directory / f'{book}-{nn}.examples').write_text(trivial_example(status) + trailer(status), encoding='utf-8')
        for model in ('67', '97'):
            (directory / f'{book}-{nn}.{model}.script').unlink(missing_ok=True)
        scripted = False
        failure = stamp(book, nn, directory)
    return book, nn, steps, status, scripted, failure


def card_status_check(card, status):
    got = pac_collection.card_status(card)
    want = {k: status[k] for k in ('angle', 'digits', 'format', 'flags_on')}
    return got['angle'] == want['angle'] and got['digits'] == want['digits'] and \
        got['format'] == want['format'] and got['flags_on'] == want['flags_on']


def truncate(text, limit):
    data = text.encode('utf-8')
    if len(data) <= limit:
        return text
    cut = data[:limit - 3].decode('utf-8', 'ignore').rstrip()
    return cut + '...'


def label_text(upper, lower):
    upper, lower = upper.strip(), lower.strip()
    text = upper + (f'; f: {lower}' if lower else '')
    return truncate(text, 39) if text else ''


def flat_label(text):
    """Labels in the manifest are plain text: the markup of labels.cards is reduced to what it spells."""
    t = re.sub(r'\\stack\{([^}]*)\}\{([^}]*)\}', r'\1/\2', text)
    t = re.sub(r'\\(?:bar|hat)\{([^}]*)\}', r'\1', t)
    t = re.sub(r'[_^]\{([^}]*)\}', r'\1', t)
    return t.replace('\\\\', ' ')


MISSING_MANUALS = set()


def manual_sha(index, book, manual):
    """SHA-256 of the book's PDF; without the PDF (a clean tree) the committed one stands; `check --manuals` needs every PDF."""
    if manual.is_file():
        return sha(manual)
    MISSING_MANUALS.add(book)
    path = collection_dir(index) / 'provenance.json'
    if path.is_file():
        return json.loads(path.read_text(encoding='utf-8'))['books'][book]['manual_sha256']
    raise SystemExit(f'{manual.relative_to(ROOT)} is missing and no committed hash exists')


@functools.lru_cache(maxsize=None)
def pac_cards():
    """{(pac, card): (printed ID, pac name)} of the HP-67/97 application pacs' coded sides."""
    import card_vector
    out = {}
    for f in sorted(card_vector.DATA.glob('cards-hp67-97-*.cards')):
        if card_vector.pac_number(f.stem) is None:
            continue
        manifest = ROOT / 'pacs' / f.stem / 'manifest.xml'
        pac = ET.parse(manifest).find('pac') if manifest.is_file() else None
        name = re.sub(r'^HP-(?:67/97|67|97) ', '', pac.get('name')) if pac is not None else f.stem
        for _side, lines in card_vector.parse(f):
            v = {l.split(':', 1)[0]: l.split(':', 1)[1].strip() for l in lines if l.startswith(('id:', 'pac:', 'card:'))}
            if v.get('id') and v.get('card', '').isdigit():
                out.setdefault((int(v['pac']), int(v['card'])), (v['id'], name))
    return out


def reused_card(block):
    """Why a Users' Library card carries a pac's code: its book prints that pac's own card."""
    pac, card = int(block['pac']), int(block['card'])
    printed, name = pac_cards()[(pac, card)]
    page = block['printed'] or block['page']
    return (f"{printed} of HP's {name}: the book prints that card (PDF page {page}), so the card draws its white code "
            f"squares, N = 40 x {pac} + {card} = {40 * pac + card}, read off the page")


# What the user must know about a program that does not do what its book says.
CARD_NOTES = {
    ('calendars', '05'): "Not verified: for months after February it gives other years than the book. The book's examples "
                         "1, 3 and 5 do not come out; 2 and 4 do. HP's listing is kept as printed",
}


def build_manifest(index, group, results, out=None):
    directory = collection_dir(index)
    out = out or directory
    lib = ET.Element('library', version='1')
    for book in group:
        ET.SubElement(lib, 'pac', id=pac_id(book), name=PAC_NAME + printed_title(book))
    provenance = {'books': {}}
    notes = []
    for book in group:
        blocks = ul_cards.parse_labels(book)
        title = printed_title(book)
        programs = {row[0]: row for row in ul_cards.programs(book)}
        manual = MANUALS / f'hp6797-ul-{book}.pdf'
        entry = provenance['books'][book] = {'pac': pac_id(book), 'title': PAC_NAME + title,
                                              'manual': str(manual.relative_to(ROOT)), 'manual_sha256': manual_sha(index, book, manual),
                                              'programs': {}}
        shown = dict(ul_cards.shown_sides(book))
        for nn, path in sorted(listing_files(book).items()):
            stem = f'{book}-{nn}'
            steps = results[(book, nn)]['steps']
            sides = side_count(steps)
            block = blocks.get(nn)
            entry['programs'][nn] = {'listing_sha256': sha(path), 'steps': steps, 'sides': sides,
                                     'scripted_examples': results[(book, nn)]['scripted'],
                                     'status': results[(book, nn)]['status'],
                                     'cards': {f'{stem}-{s}.xml': sha(directory / f'{stem}-{s}.xml') for s in range(1, sides + 1)}}
            if block:
                entry['programs'][nn]['labels'] = block['source'] or f'the card drawn on PDF page {block["page"]} (User Instructions)'
            if block and block['card']:
                entry['programs'][nn]['card_code'] = reused_card(block)
        titles = {nn: program[1] for nn, program in programs.items()}
        for nn, sides in shown.items():
            for index, (card_id, listing, side) in enumerate(sides):
                _, _, first, last = programs[listing]
                steps = results[(book, listing)]['steps']
                block = blocks.get(listing)
                name = ul_cards.shown_title(nn, sides, index, titles)
                card = ET.SubElement(lib, 'card', kind='hp67-xml')
                ET.SubElement(card, 'pac').text = pac_id(book)
                ET.SubElement(card, 'id').text = card_id
                ET.SubElement(card, 'file').text = f'{book}-{listing}-{side}.xml'
                ET.SubElement(card, 'title').text = truncate(name, 79)
                ET.SubElement(card, 'steps').text = str(min(ul_cards.STEPS_PER_SIDE, steps - ul_cards.STEPS_PER_SIDE * (side - 1)))
                origin = f'UL Solutions: {title}, PDF {first}-{last}, program {listing}; listing keyed into the stock HP-97 ROM, '
                if (book, listing) in CARD_NOTES:
                    origin = f'UL Solutions: {title}, PDF {first}-{last}, program {listing}. ' + CARD_NOTES[book, listing]
                elif results[(book, listing)]['scripted']:
                    origin += 'examples run, card ROM-written, 67/97 reload checked'
                else:
                    origin += "card ROM-written, 67/97 reload checked. The book's examples were not run on this card"
                ET.SubElement(card, 'provenance').text = origin
                if block:
                    for j, key in enumerate('ABCDE'):
                        text = flat_label(label_text(block['n'][j], block['f'][j]))
                        if text:
                            ET.SubElement(card, 'label', key=key).text = text
    ET.indent(lib)
    (out / 'manifest.xml').write_text("<?xml version='1.0' encoding='utf-8'?>\n" + ET.tostring(lib, encoding='unicode') + '\n')
    provenance['method'] = ('Printed HP-97 (or HP-67) listings of the Users\' Library Solutions books, transcribed and checked '
                            'in pacs/programs-ul-6797 (tools/ul_6797.py); each is keyed into the stock HP-97 ROM through its '
                            'keyboard, its worked-example script runs (tools/stamp_card.c, the loader\'s np_script_run), the '
                            'card is written through the ROM and read back into a fresh HP-97 and HP-67 where the script runs '
                            'again. No program or card words are constructed. SET STATUS: from the form; what the form leaves '
                            'blank is the power-on state (DEG, FIX 2, flags clear).')
    (out / 'provenance.json').write_text(json.dumps(provenance, indent=1, ensure_ascii=False) + '\n', encoding='utf-8')
    return notes


def readme(index, group, results, out=None):
    out = out or collection_dir(index)
    rows, plain = [], []
    for book in group:
        n = sum(1 for k in results if k[0] == book)
        scripted = sum(1 for k, v in results.items() if k[0] == book and v['scripted'])
        rows.append(f'| `{pac_id(book)}` | {PAC_NAME}{printed_title(book)} | {n} | {scripted} |')
        plain += [f'`{book}-{k[1]}`' for k, v in sorted(results.items()) if k[0] == book and not v['scripted']]
    drawn = (ul_cards.VECTOR / f'{ul_cards.collection_name(index)}.cards').is_file()
    lines = [f'# {PAC_NAME}{" ".join(printed_title(book) for book in group)}', '',
             'Every program of this HP-67/97 Users\' Library Solutions book, as magnetic-card sides.',
             'Each card was keyed from the checked listing (`pacs/programs-ul-6797/<book>/97/NN Title.txt`) into the stock HP-97 ROM,',
             'its worked-example script run, the card written through the ROM and read back into a fresh HP-97 and HP-67 where the',
             'script runs again (`tools/ul_pacs.py`, `np-stamp-card`).' + (' The label card drawings are in'
             if drawn else ' The book draws no label card.'),
             *([f'`pacs/card-vector/{ul_cards.collection_name(index)}.cards` (`tools/ul_cards.py`).'] if drawn else []), '',
             '| pac id | pac name | programs | with the book\'s worked examples |', '| --- | --- | ---: | ---: |'] + rows + ['']
    if plain:
        lines += ['Programs whose card is checked only by the display after the status below, because the book\'s script for them',
                  'does not run unchanged on the stamped card (or the book has none): ' + ', '.join(plain) + '.', '']
    lines += ['SET STATUS recorded on each card is the form\'s; what the form leaves blank is the calculator\'s power-on state',
              '(DEG, FIX 2, flags 0-3 clear).', '']
    (out / 'README.md').write_text('\n'.join(lines), encoding='utf-8')


def build(books_filter, jobs):
    groups = ul_cards.collections()
    failures = []
    for index, group in enumerate(groups):
        directory = collection_dir(index)
        directory.mkdir(exist_ok=True)
        todo = [b for b in group if not books_filter or b in books_filter]
        if not todo:
            continue
        work = [(book, nn, path, directory) for book in todo for nn, path in sorted(listing_files(book).items())]
        results = {}
        with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
            for book, nn, steps, status, scripted, failure in pool.map(scenario_job, work):
                if steps is None and not failure:
                    continue
                if failure:
                    failures.append(f'{book} {nn}: {failure.strip().splitlines()[-3:] if isinstance(failure, str) else failure}')
                    continue
                results[(book, nn)] = {'steps': steps, 'status': status, 'scripted': scripted}
        # the books not rebuilt keep what is recorded
        if books_filter:
            print(f'{directory.name}: {len(results)} programs stamped (python3 tools/ul_pacs.py manifest when all books are in)')
            continue
        try:
            rebuilt = refresh(index, group, results)
            print(f'{directory.name}: {len(rebuilt)} programs')
        except SystemExit as incomplete:
            failures.append(str(incomplete))
    for line in failures:
        print('FAILED', line)
    return 1 if failures else 0


def recorded(index, group):
    """Results as the committed provenance of the collection holds them."""
    path = collection_dir(index) / 'provenance.json'
    out = {}
    if path.is_file():
        for book, entry in json.loads(path.read_text(encoding='utf-8'))['books'].items():
            for nn, p in entry['programs'].items():
                out[(book, nn)] = {'steps': p['steps'], 'status': p['status'], 'scripted': p['scripted_examples']}
    return out


def refresh(index, group, results, out=None):
    merged = recorded(index, group)
    merged.update(results)
    for book in group:       # a program on disk with no record is described from its files
        for nn, path in listing_files(book).items():
            if (book, nn) not in merged:
                directory = collection_dir(index)
                stem = f'{book}-{nn}'
                scripted = (directory / f'{stem}.examples').read_text(encoding='utf-8').startswith('script ')
                if not scripted:
                    for model in ('67', '97'):
                        (directory / f'{stem}.{model}.script').unlink(missing_ok=True)
                merged[(book, nn)] = {'steps': listing_text(book, nn, path)[1], 'status': status_of(path.read_text(encoding='utf-8')),
                                      'scripted': scripted}
    missing = [k for k in merged if not (collection_dir(index) / f'{k[0]}-{k[1]}-1.xml').is_file()]
    if missing:
        raise SystemExit(f'{collection_dir(index).name}: no card yet for {missing[:5]}')
    build_manifest(index, group, merged, out)
    readme(index, group, merged, out)
    return merged


def manifest_only():
    for index, group in enumerate(ul_cards.collections()):
        refresh(index, group, {})
        print(f'{collection_dir(index).name}: manifest written')
    return 0


def check_status():
    bad = []
    for index, group in enumerate(ul_cards.collections()):
        directory = collection_dir(index)
        data = json.loads((directory / 'provenance.json').read_text(encoding='utf-8'))
        for book, entry in data['books'].items():
            for nn, p in entry['programs'].items():
                if not card_status_check(directory / f'{book}-{nn}-1.xml', p['status']):
                    bad.append(f'{book} {nn}: card records {pac_collection.card_status(directory / f"{book}-{nn}-1.xml")}, form {p["status"]}')
    return bad


def check_sources():
    """The listings, scenarios and script copies next to the cards are what the books' files say now."""
    import tempfile
    bad = []
    with tempfile.TemporaryDirectory() as tmp:
        scratch = Path(tmp)
        for index, group in enumerate(ul_cards.collections()):
            directory = collection_dir(index)
            for book in group:
                for nn, path in sorted(listing_files(book).items()):
                    stem = f'{book}-{nn}'
                    steps, status, scripted = prepare(book, nn, path, scratch)
                    if scripted and not (directory / f'{stem}.examples').read_text(encoding='utf-8').startswith('script '):
                        # the book's script did not run on the stamped card: the display check stands in
                        (scratch / f'{stem}.examples').write_text(trivial_example(status) + trailer(status), encoding='utf-8')
                        for model in ('67', '97'):
                            (scratch / f'{stem}.{model}.script').unlink(missing_ok=True)
                    for name in (f'{stem}.listing', f'{stem}.examples', f'{stem}.67.script', f'{stem}.97.script'):
                        mine, theirs = scratch / name, directory / name
                        if mine.exists() != theirs.exists() or (mine.exists() and mine.read_bytes() != theirs.read_bytes()):
                            bad.append(f'{directory.name}/{name} is not what the book\'s files give (python3 tools/ul_pacs.py build)')
    return bad


def check(manuals):
    bad = []
    for index, group in enumerate(ul_cards.collections()):
        directory = collection_dir(index)
        if not (directory / 'manifest.xml').is_file():
            bad.append(f'{directory.name}: no manifest.xml')
            continue
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            refresh(index, group, {}, Path(tmp))
            for n in ('manifest.xml', 'provenance.json', 'README.md'):
                if (directory / n).read_bytes() != (Path(tmp) / n).read_bytes():
                    bad.append(f'{directory.name}/{n} is not current (python3 tools/ul_pacs.py manifest)')
        data = json.loads((directory / 'provenance.json').read_text(encoding='utf-8'))
        for book, entry in data['books'].items():
            sides = {c for p in entry['programs'].values() for c in p['cards']}
            shown = {f'{book}-{listing}-{side}.xml' for _nn, s in ul_cards.shown_sides(book) for _c, listing, side in s}
            ids = {c.findtext('file') for c in ET.parse(directory / 'manifest.xml').getroot().findall('card') if c.findtext('pac') == pac_id(book)}
            if ids != shown or not shown <= sides:
                bad.append(f'{book}: manifest and cards differ')
            for d, deck in ul_cards.DECKS.get(book, {}).items():
                resident = (directory / f'{book}-{deck[0][0]}-1.xml').read_bytes()
                for listing in {listing for listing, _s in deck} - {deck[0][0]}:
                    if (directory / f'{book}-{listing}-1.xml').read_bytes() != resident:
                        bad.append(f'{book} {listing}: its first side is not the resident side of deck {d}')
    bad += check_status() + check_sources()
    if manuals and MISSING_MANUALS:
        bad.append(f'{len(MISSING_MANUALS)} books are not in pacs/manuals-ul-6797 (tools/fetch_pac_manuals.py)')
    for line in bad:
        print(line)
    return 1 if bad else 0


def verify_ids(book, nn, sides):
    """The manifest ids of a listing's sides. In a deck (ul_cards.DECKS) a side the library does not show is its
    copy of the deck's resident side (check() compares them), which stands in for it."""
    shown = {(listing, side): card_id for _nn, s in ul_cards.shown_sides(book) for card_id, listing, side in s}
    resident = {listing: deck[0] for deck in ul_cards.DECKS.get(book, {}).values() for listing, _s in deck}
    return [shown.get((nn, s)) or shown[resident[nn][0], 1] for s in range(1, sides + 1)]


def verify_job(job):
    stamp, index, book, nn, sides, model = job
    directory = collection_dir(index)
    stem = f'{book}-{nn}'
    ids = ','.join(verify_ids(book, nn, sides))
    result = run([stamp, '--verify', KML[model], directory / 'manifest.xml', ids, directory / f'{stem}.examples'])
    if result.returncode:
        lines = result.stderr.strip().splitlines()
        detail = lines[-1] if lines else f'np-stamp-card exited with status {result.returncode}'
        return f'{book} {nn} on the {model}: {detail}'
    return None


def verify(books_filter, jobs, stamp=STAMP):
    work = []
    for index, group in enumerate(ul_cards.collections()):
        data = json.loads((collection_dir(index) / 'provenance.json').read_text(encoding='utf-8'))
        for book, entry in data['books'].items():
            if books_filter and book not in books_filter:
                continue
            for nn, p in entry['programs'].items():
                for model in ('67', '97'):
                    work.append((stamp, index, book, nn, p['sides'], model))
    bad = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        for line in pool.map(verify_job, work):
            if line:
                bad.append(line)
                print('FAIL', line)
    print(f'{len(work)} card checks, {len(bad)} failed')
    return 1 if bad else 0


def main(argv):
    jobs = 4
    if '--jobs' in argv:
        i = argv.index('--jobs')
        jobs = int(argv[i + 1])
        argv = argv[:i] + argv[i + 2:]
    if not argv:
        sys.exit(__doc__)
    cmd, rest = argv[0], argv[1:]
    if cmd == 'build':
        return build(set(rest), jobs)
    if cmd == 'manifest':
        return manifest_only()
    if cmd == 'check':
        return check('--manuals' in rest)
    if cmd == 'verify':
        stamp = STAMP
        if '--stamp' in rest:
            i = rest.index('--stamp')
            if i + 1 == len(rest):
                sys.exit('--stamp requires a path')
            stamp = Path(rest[i + 1])
            rest = rest[:i] + rest[i + 2:]
        return verify(set(rest), jobs, stamp)
    sys.exit(__doc__)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
