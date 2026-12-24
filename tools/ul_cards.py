#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Users' Library hand-label cards: find each program's card drawing in the book scans.

The HP-67/97 Users' Library Solutions books draw the hand-labelled card of each program on its
User Instructions page: the card outline, the program's name, the side arrows, the gold (f) labels
above the white A-E labels. This tool finds those pages and crops the drawings so they can be read.

    ul_cards.py pages BOOK              PDF pages of the book that carry a card drawing (page, ink box)
    ul_cards.py crops BOOK OUTDIR       one PNG per such page: the card drawing at 220 dpi
    ul_cards.py sheet BOOK OUTDIR [N [DPI]]  contact sheets, N crops each (default 5) at DPI (default 130; 180 for handwriting)
    ul_cards.py survey BOOK...          drawings found per program (missing / several)
    ul_cards.py check [BOOK...]         every program has its label block; fields are well formed
    ul_cards.py build                   write pacs/card-vector/cards-hp67-97-ul-BOOK.cards from each book's labels.cards
    ul_cards.py note BOOK               append the 'Label cards' section (pages, LOOK cells) to the book README
    ul_cards.py render BOOK NN OUT.png  draw one program's card (np-card-vector-render) to look at it
    ul_cards.py map BOOK                each program of the book (from its README table) and the card-drawing
                                        pages inside its PDF page range
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import card_vector

ROOT = Path(__file__).resolve().parent.parent
MANUALS = ROOT / 'pacs/manuals-ul-6797'


def pdf(book):
    return MANUALS / f'hp6797-ul-{book}.pdf'


def page_count(book):
    out = subprocess.run(['pdfinfo', str(pdf(book))], capture_output=True, text=True, check=True).stdout
    return int(next(l.split()[1] for l in out.splitlines() if l.startswith('Pages:')))


def card_bars(im):
    """y positions (fractions of the page height) of card outlines: a thick black bar 40-75% of
    the width (the top of the card's outline), anywhere on the page."""
    import numpy as np
    g = np.asarray(im.convert('L'))
    h, w = g.shape
    ys = []
    for y in range(int(h * 0.03), int(h * 0.97)):
        row = g[y] < 90
        padded = np.concatenate(([False], row, [False]))
        edges = np.flatnonzero(padded[1:] != padded[:-1])
        if len(edges) >= 2 and 0.40 * w < int((edges[1::2] - edges[::2]).max()) < 0.75 * w:
            ys.append(y / h)
    bars = []
    for y in ys:
        if not bars or y - bars[-1][-1] > 0.02:
            bars.append([y])
        else:
            bars[-1].append(y)
    tops = [b[0] for b in bars]
    # a card is a top bar and a bottom bar 6-10% of the page height below it (a lone rule is not a card)
    return [t for t in tops if any(0.055 < u - t < 0.10 for u in tops)]


def find_bars(book, dpi=40):
    """[(pdf page, y of a card's top bar)] over the whole book."""
    with tempfile.TemporaryDirectory() as d:
        subprocess.run(['pdftoppm', '-r', str(dpi), '-gray', '-png', str(pdf(book)), f'{d}/p'], check=True)
        found = []
        for f in sorted(Path(d).glob('p-*.png')):
            for y in card_bars(Image.open(f)):
                found.append((int(f.stem.split('-')[1]), y))
    return found


def header_text(book, page):
    """OCR of the page's title band."""
    with tempfile.TemporaryDirectory() as d:
        subprocess.run(['pdftoppm', '-r', '100', '-f', str(page), '-l', str(page), '-singlefile', '-png',
                        str(pdf(book)), f'{d}/p'], check=True)
        im = Image.open(f'{d}/p.png')
        w, h = im.size
        im.crop((0, 0, w, int(h * 0.075))).save(f'{d}/h.png')
        return subprocess.run(['tesseract', f'{d}/h.png', '-', '--psm', '7'], capture_output=True, text=True).stdout.strip()


def instruction_bars(book):
    """Card outlines on User Instructions pages: the pages with a card bar whose title band does not
    read as a listing or a description (OCR; a band that reads as nothing is kept)."""
    by_page = {}
    for page, y in find_bars(book):
        by_page.setdefault(page, []).append(y)
    keep = []
    for page, ys in sorted(by_page.items()):
        text = header_text(book, page).lower()
        if 'instruction' in text or not any(k in text for k in ('listing', 'description', 'program', 'registers', 'introduction')):
            keep += [(page, y) for y in ys]
    return keep


def find_pages(book, dpi=40):
    return sorted({p for p, _y in find_bars(book, dpi)})


def crop(book, page, dpi=220, y=0.085):
    with tempfile.TemporaryDirectory() as d:
        subprocess.run(['pdftoppm', '-r', str(dpi), '-f', str(page), '-l', str(page), '-singlefile', '-png',
                        str(pdf(book)), f'{d}/p'], check=True)
        im = Image.open(f'{d}/p.png').convert('RGB')
    w, h = im.size
    return im.crop((0, max(0, int(h * (y - 0.012))), w, min(h, int(h * (y + 0.125)))))


def programs(book):
    """[(NN, title, first PDF page, last PDF page)]: one per listing of the book, from the listing's
    'source:' header ("... (book pages 1-5; PDF pages 5-9) ..."), the model-67 copy first."""
    import re
    rows = {}
    base = ROOT / 'pacs/programs-ul-6797' / book
    for model in ('67', '97'):
        for f in sorted((base / model).glob('*.txt')) if (base / model).is_dir() else []:
            m = re.match(r'(\d{2}[a-z]?)\s+(.*)\.txt$', f.name)
            if not m or m.group(1) in rows:
                continue
            text = f.read_text(encoding='utf-8')
            sm = re.search(r'PDF pages? (\d+)(?:\s*[-–]\s*(\d+))?', text.split('\n\n')[0] if False else
                           next((l for l in text.splitlines() if l.startswith('source:')), ''))
            if sm:
                rows[m.group(1)] = (m.group(1), m.group(2), int(sm.group(1)), int(sm.group(2) or sm.group(1)))
    return sorted(rows.values())


STEPS_PER_SIDE = 112
VECTOR = ROOT / 'pacs/card-vector'


def books():
    return sorted(p.name for p in (ROOT / 'pacs/programs-ul-6797').iterdir() if p.is_dir())


def labels_path(book):
    return ROOT / 'pacs/programs-ul-6797' / book / 'labels.cards'


TEXT_FIELDS = ('page', 'title', 'source', 'turned', 'rotate', 'pac', 'card', 'printed')

# A program on more than one card whose later sides are segments read over a resident part: each
# listing is the memory image, so the ROM writes every listing on two sides, the first repeating the resident part.
# The library shows the cards as printed: {book: {deck NN: [(listing NN, side), ...]}}, in card order, two sides to a
# card. thermal 07: card 1 is 07a (controller, then the parallel and counter flow segment); card 2 is the segments
# of 07b and 07c (steps 113 on), whose first sides are copies of 07a's.
DECKS = {'thermal': {'07': (('07a', 1), ('07a', 2), ('07b', 2), ('07c', 2))}}


def parse_labels(book):
    """{NN: {'page': , 'title': , 'f': [5], 'n': [5], 'line': , 'source': , 'turned': , 'rotate': }} of the book's
    labels.cards. source: where the labels come from when not from the card drawn on page (the
    User Instructions and listing of a program whose drawing is blank, or a picture of the card); turned: a line
    printed upside down along the bottom edge (a two-way card's other legend); rotate: 180 for a side read with
    the card turned. pac, card: the code of an HP application pac's own card that the book prints for the program
    (pasted into its page, white squares and all), so the card draws that pac card's squares; printed: the PDF
    page that shows it, when not page."""
    out, cur = {}, None
    path = labels_path(book)
    if not path.is_file():
        return out
    for no, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        if line.startswith('#') or not line.strip():
            continue
        m = re.match(r'\[(\d{2}[a-z]?)\]$', line)
        if m:
            cur = out[m.group(1)] = {'page': '', 'title': '', 'f': [''] * 5, 'n': [''] * 5, 'line': no,
                                     'source': '', 'turned': '', 'rotate': '', 'pac': '', 'card': '', 'printed': ''}
        elif cur is not None:
            key, _, value = line.partition(':')
            value = value.strip() if key in TEXT_FIELDS else value.lstrip()
            if key in ('f', 'n'):
                parts = value.split('|')
                cur[key] = parts + [''] * (5 - len(parts)) if len(parts) <= 5 else parts
            elif key in TEXT_FIELDS:
                cur[key] = value
            else:
                raise ValueError(f'{path}:{no}: unknown field {key!r}')
    return out


def listing_steps(book):
    """{NN: steps} of the book's listings (the model-67 copy)."""
    steps = {}
    base = ROOT / 'pacs/programs-ul-6797' / book
    for model in ('67', '97'):
        if not (base / model).is_dir():
            continue
        for f in sorted((base / model).glob('*.txt')):
            m = re.match(r'(\d{2}[a-z]?)\s', f.name)
            if m and m.group(1) not in steps:
                steps[m.group(1)] = sum(1 for l in f.read_text(encoding='utf-8').splitlines() if re.match(r'\d{3}\s', l))
    return steps


def side_ids(book):
    """[(NN, [card ids])]: each listing's sides as the card library will name them."""
    out = []
    for nn, n in sorted(listing_steps(book).items()):
        sides = max(1, -(-n // STEPS_PER_SIDE))
        out.append((nn, [f'{book}-{nn}-{k}' for k in range(1, sides + 1)]))
    return out


def shown_sides(book):
    """[(NN, [(card id, listing NN, side)])]: the card sides the library shows: each listing's sides (side_ids), but
    a deck (DECKS) once, at its first listing, as its printed cards."""
    decks = DECKS.get(book, {})
    in_deck = {nn: d for d, sides in decks.items() for nn, _s in sides}
    out = []
    for nn, ids in side_ids(book):
        d = in_deck.get(nn)
        if d is None:
            out.append((nn, [(card_id, nn, k) for k, card_id in enumerate(ids, 1)]))
        elif nn == decks[d][0][0]:
            out.append((d, [(f'{book}-{d}-{k}', listing, side) for k, (listing, side) in enumerate(decks[d], 1)]))
    return out


def shown_title(number, sides, display_index, titles):
    """The printed program title and the side shown in the library."""
    _, listing, side = sides[display_index]
    if len(sides) > 2 or any(entry[1] != number for entry in sides):
        title = re.sub(r' \(card .*\)$', '', titles[sides[0][1]])
        return f'{number} {title} (card {display_index // 2 + 1} side {display_index % 2 + 1})'
    suffix = f' (side {side}/{len(sides)})' if len(sides) > 1 else ''
    return f'{number} {titles[listing]}{suffix}'


def collections():
    """[[book]]: one collection per book, alphabetically."""
    return [[book] for book in books()]


def collection_name(index):
    return f'cards-hp67-97-ul-{books()[index]}'


def check_book(book):
    """Problems of the book's labels.cards: a program without a block, a block without a program, bad fields."""
    problems = []
    progs = {nn: t for nn, t, _a, _b in programs(book)}
    blocks = parse_labels(book)
    if labels_path(book).is_file() and 'draws no label card' in labels_path(book).read_text(encoding='utf-8'):
        return ['{}: labels.cards has blocks although it says the book draws no card'.format(book)] if blocks else []
    for nn in progs:
        if nn not in blocks:
            problems.append(f'{book}: program {nn} {progs[nn]} has no label block')
    for nn, b in blocks.items():
        if nn not in progs:
            problems.append(f'{book}: label block [{nn}] is not a program of the book')
            continue
        if not b['page'].isdigit():
            problems.append(f"{book} [{nn}]: page missing")
        if bool(b['pac']) != bool(b['card']) or (b['printed'] and not b['card']):
            problems.append(f'{book} [{nn}]: pac: and card: go together (printed: with them)')
        for key in ('pac', 'card', 'printed'):
            if b[key] and not b[key].isdigit():
                problems.append(f'{book} [{nn}] {key}: a number expected')
        for row in ('f', 'n'):
            if len(b[row]) != 5:
                problems.append(f'{book} [{nn}] {row}: {len(b[row])} fields, 5 expected (A-E separated by |)')
    return problems


def build_cards():
    groups = collections()
    for k, group in enumerate(groups):
        if not any(parse_labels(book) for book in group):
            continue        # a book with no label blocks
        lines = [f'# HP-67/97 Users\' Library Solutions: the hand-label cards of the book {", ".join(group)}.',
                 '# Generated by tools/ul_cards.py build from pacs/programs-ul-6797/<book>/labels.cards; do not edit.',
                 '# Each side of a program carries the program\'s label card (its sides are numbered 1, 2 ...).', '']
        for book in group:
            blocks = parse_labels(book)
            titles = {nn: t for nn, t, _a, _b in programs(book)}
            for _nn, sides in shown_sides(book):
                for card_id, nn, _side in sides:
                    b = blocks.get(nn)
                    if b is None:          # not transcribed yet
                        continue
                    origin = b['source'] or f'drawn on PDF page {b["page"]} of the book'
                    lines += [f'# {book} program {nn}: {origin}', f'[{card_id}]', f'title: {b["title"] or titles[nn]}',
                              'f: ' + '|'.join(b['f']), 'n: ' + '|'.join(b['n'])]
                    lines += [f'turned: {b["turned"]}'] * bool(b['turned']) + [f'rotate: {b["rotate"]}'] * bool(b['rotate'])
                    if b['card']:      # the book prints the pac's own card: its squares (card_vector.py codes checks the pair)
                        lines += [f'pac: {b["pac"]}', f'card: {b["card"]}']
                    lines.append('')
        path = VECTOR / (collection_name(k) + '.cards')
        path.write_text('\n'.join(lines), encoding='utf-8')
        card_vector.rewrite(path)      # the canonical layout tools/card_vector.py check expects
        print(f'{collection_name(k)}: {sum(1 for l in lines if l.startswith("["))} sides')
    return 0


def main(argv):
    if argv[1:2] == ['check']:
        bad = []
        for book in argv[2:] or books():
            bad += check_book(book)
        print('\n'.join(bad) or 'label blocks: ok')
        return 1 if bad else 0
    if len(argv) == 3 and argv[1] == 'note':
        book = argv[2]
        blocks = parse_labels(book)
        pages = sorted({int(b['page']) for b in blocks.values() if b['page'].isdigit()})
        looks, cur = [], None
        for line in labels_path(book).read_text(encoding='utf-8').splitlines():
            m = re.match(r'\[(\d{2}[a-z]?)\]$', line)
            if m:
                cur = m.group(1)
            elif line.startswith('# LOOK'):
                looks.append(f'- {cur}: {line[1:].strip()[len("LOOK:"):].strip()}')
            elif line.startswith('# ') and cur and not line.startswith('# LOOK') and False:
                pass
        notes = ['', '## Label cards', '',
                 f"`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages "
                 f"{', '.join(map(str, pages))}; tools/ul_cards.py, pacs/programs-ul-6797/README.md \"The label card\"). "
                 f"{len(blocks)} programs.", '']
        notes += ['Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):', ''] + looks + [''] if looks else \
                 ['No cell is marked LOOK.', '']
        readme = ROOT / 'pacs/programs-ul-6797' / book / 'README.md'
        text = readme.read_text(encoding='utf-8')
        if '## Label cards' in text:
            text = text[:text.index('\n## Label cards')]
        readme.write_text(text.rstrip('\n') + '\n' + '\n'.join(notes), encoding='utf-8')
        return 0
    if argv[1:2] == ['build']:
        return build_cards()
    if len(argv) == 5 and argv[1] == 'render':
        build_cards()
        groups = collections()
        group = next(i for i, g in enumerate(groups) if argv[2] in g)
        ident = dict(side_ids(argv[2]))[argv[3]][0]
        renderer = ROOT / 'build/native-small/np-card-vector-render'
        subprocess.run([str(renderer), str(VECTOR / (collection_name(group) + '.cards')), ident, '1240', argv[4], 'ffffff'], check=True)
        return 0
    if len(argv) >= 3 and argv[1] == 'survey':
        # survey BOOK...: programs vs card drawings found in each program's PDF range
        for book in argv[2:]:
            bars = instruction_bars(book)
            progs = programs(book)
            missing = [nn for nn, _t, a, b in progs if not [q for q in bars if a <= q[0] <= b]]
            multi = [nn for nn, _t, a, b in progs if len([q for q in bars if a <= q[0] <= b]) > 1]
            print(f'{book}: {len(progs)} programs, {len(bars)} drawings, missing {missing}, several {multi}', flush=True)
        return 0
    if len(argv) == 3 and argv[1] == 'map':
        pages = find_pages(argv[2])
        for nn, title, a, b in programs(argv[2]):
            print(nn, title[:40], f'{a}-{b}', [q for q in pages if a <= q <= b])
        return 0
    if len(argv) >= 3 and argv[1] == 'pages':
        print(' '.join(map(str, find_pages(argv[2]))))
        return 0
    if len(argv) == 4 and argv[1] == 'crops':
        out = Path(argv[3])
        out.mkdir(parents=True, exist_ok=True)
        for p in find_pages(argv[2]):
            crop(argv[2], p).save(out / f'{argv[2]}-{p:03d}.png')
        return 0
    if len(argv) >= 4 and argv[1] == 'sheet':
        n = int(argv[4]) if len(argv) > 4 else 5
        dpi = int(argv[5]) if len(argv) > 5 else 130
        out = Path(argv[3])
        out.mkdir(parents=True, exist_ok=True)
        bars = instruction_bars(argv[2])
        items = []                         # (label, (page, y) or None)
        for nn, title, a, b in programs(argv[2]):
            cand = [(q, y) for q, y in bars if a <= q <= b]
            for q in cand or [None]:
                items.append((f'{argv[2]} {nn} {title[:40]}  PDF {q[0] if q else "NONE (range %d-%d)" % (a, b)}'
                              + (f' y={q[1]:.2f}' if q else ''), q))
        for s0 in range(0, len(items), n):
            group = items[s0:s0 + n]
            crops = [crop(argv[2], q[0], dpi, q[1]) if q else Image.new('RGB', (1100, 60), 'white') for _l, q in group]
            w = max(c.width for c in crops)
            sheet = Image.new('RGB', (w, sum(c.height + 22 for c in crops)), 'white')
            draw = ImageDraw.Draw(sheet)
            y = 0
            for (label, _q), c in zip(group, crops):
                draw.text((4, y + 4), label, fill='red')
                sheet.paste(c, (0, y + 20))
                y += c.height + 22
            sheet.save(out / f'{argv[2]}-sheet{s0 // n + 1:02d}.png')
        print(len(items), 'cards;', sum(1 for _l, q in items if q is None), 'programs without a detected card page')
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
