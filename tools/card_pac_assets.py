#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Manifest-driven runtime card inventory; source downloads are never bundled."""
import hashlib
import re
from pathlib import Path
import shutil
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
# Decimal-only public declarations are also consumed by C and exported to JS.
LIMITS = {name: int(value) for name, value in re.findall(
    r'^#define NP_CARD_(\w+) (\d+)$',
    (ROOT / 'native/card_catalog_limits.h').read_text(), re.M)}
LICENSE_FILES = {'COPYING', 'LICENSE', 'LICENSE.txt', 'Copyright'}


VECTOR = ROOT / 'pacs/card-vector'   # drawn cards, <collection>.cards


def vector_blocks(collection, directory=VECTOR):
    """{side: staged block} for the sides of pacs/card-vector/<collection>.cards that
    are transcribed (not "status: draft"); the measuring-only trace: and patch: lines are left out."""
    path = directory / f'{collection}.cards'
    if not path.is_file():
        return {}
    blocks, side, lines = {}, None, []
    for line in path.read_text(encoding='utf-8').splitlines() + ['[']:
        if line.startswith('['):
            if side and not any(l.strip() == 'status: draft' for l in lines):
                blocks[side] = '\n'.join([f'[{side}]'] + [l for l in lines if l.strip() and not l.startswith(('trace:', 'patch:'))]) + '\n'
            side, lines = line.strip()[1:-1] or None, []
        elif side and not line.startswith('#'):
            lines.append(line)
    return blocks


def opposite_tabs(library, files, collection):
    """Pair the two catalogued sides of a physical card by pac and printed name.
    The web frontend fetches one track, so stage the *other* end with its art.
    A lone track retains the corner recorded in the drawing at its far end.
    """
    names = {(c.findtext('pac'), c.findtext('name') or c.findtext('id')): c
             for c in library.findall('card') if c.get('kind') == 'hp67-xml'}
    tabs = {}
    for (pac, name), second in names.items():
        prefix, dash, number = name.rpartition('-')
        if not dash or not number.isdecimal() or int(number) % 2 or not int(number):
            continue
        previous = int(number) - 1
        first = names.get((pac, f'{prefix}-{previous}'))
        if first is None and previous == 1:
            first = names.get((pac, prefix))
        if first is None or ((pac, prefix) not in names and (pac, prefix+'-1') not in names):
            continue
        for track, side, other in ((1, first, second), (2, second, first)):
            media = files[Path(collection) / side.findtext('file')]
            annotation = f'track: {3-track}\n'
            if ET.fromstring(media).get('write-protect') == '0':
                annotation += f'tab-{track}: intact\n'
            tabs[other.findtext('id')] = annotation
    return tabs


def flat(name):
    return isinstance(name, str) and name not in ('', '.', '..') and not any(
        ord(c) < 32 or ord(c) == 127 or c in '/\\:' for c in name)


def runtime_files(source=ROOT / 'pacs'):
    """Return exact runtime paths/bytes and an inventory derived from real cards."""
    source = Path(source)
    files, collections = {}, []
    manifests = sorted(source.glob('*/manifest.xml'))
    if not manifests:
        raise ValueError(f'No card collection manifests: {source}')
    if len(manifests) > LIMITS['CATALOG_COLLECTIONS']:
        raise ValueError('Card catalog exceeds collection limit')
    total_cards = total_bytes = 0
    for manifest in manifests:
        collection = manifest.parent.name
        if not flat(collection):
            raise ValueError(f'Invalid card collection directory: {collection}')
        if manifest.is_symlink() or manifest.parent.is_symlink():
            raise ValueError(f'Symlinked card collection: {manifest}')
        data = manifest.read_bytes()
        if len(data) > LIMITS['FILE_BYTES'] or b'\0' in data or b'<!DOCTYPE' in data.upper() or b'<!ENTITY' in data.upper():
            raise ValueError(f'Unsafe/oversized card manifest: {manifest}')
        try:
            library = ET.fromstring(data)
        except ET.ParseError as error:
            raise ValueError(f'Invalid card manifest {manifest}: {error}') from error
        if library.tag != 'library' or library.get('version') != '1':
            raise ValueError(f'Unsupported card manifest: {manifest}')
        pacs = {p.get('id'): p.get('name') for p in library.findall('pac')}
        if not pacs or None in pacs or len(pacs) != len(library.findall('pac')):
            raise ValueError(f'Invalid/duplicate pac declarations: {manifest}')
        selected = {'manifest.xml', 'README.md'}
        cards, identities = [], set()
        for card in library.findall('card'):
            # np_card_entry uses fixed UTF-8 byte buffers, including NUL.
            # Fail before staging instead of shipping a manifest native rejects.
            for field, capacity in (('pac', 32), ('id', 24), ('title', 80),
                                    ('file', 256), ('provenance', 256), ('label', 40)):
                for node in card.findall(field):
                    if len(node):
                        raise ValueError(f'Nested card {field}: {manifest}: {card.findtext("id")}')
                    if len((node.text or '').encode('utf-8')) >= capacity:
                        raise ValueError(f'Oversized card {field} (maximum {capacity - 1} UTF-8 bytes): {manifest}: {card.findtext("id")}')
            pac, identity, filename = (card.findtext(n) for n in ('pac', 'id', 'file'))
            kind = card.get('kind', 'hp65-prog')
            extension = {'hp65-prog': '.prog', 'hp67-xml': '.xml'}.get(kind)
            if (pac not in pacs or not flat(identity) or not flat(filename) or
                    extension is None or Path(filename).suffix.lower() != extension or
                    filename == 'manifest.xml' or not card.findtext('title') or
                    not card.findtext('provenance') or (pac, identity) in identities):
                raise ValueError(f'Invalid/duplicate card entry: {manifest}: {identity}')
            identities.add((pac, identity)); selected.add(filename)
            cards.append({'pac': pac, 'id': identity, 'file': filename, 'kind': kind})
        if not cards or len(cards) > LIMITS['LIBRARY_CARDS']:
            raise ValueError(f'Empty/oversized card collection: {manifest}')
        total_cards += len(cards)
        if total_cards > LIMITS['CATALOG_CARDS']:
            raise ValueError('Card catalog exceeds total card limit')
        selected |= {name for name in LICENSE_FILES if (manifest.parent / name).is_file()}
        # Drawn cards: <card file>.vector, the side's transcribed block.
        blocks = vector_blocks(collection, source / 'card-vector')
        hashes = {}
        library_bytes = 0
        for name in sorted(selected):
            path = manifest.parent / name
            if path.is_symlink() or not path.is_file():
                raise ValueError(f'Missing or symlinked runtime card asset: {path}')
            size = path.stat().st_size
            if size > LIMITS['FILE_BYTES']:
                raise ValueError(f'Oversized runtime card asset: {path}')
            library_bytes += size
            total_bytes += size
            if library_bytes > LIMITS['LIBRARY_BYTES']:
                raise ValueError('Card collection exceeds byte limit')
            if total_bytes > LIMITS['CATALOG_BYTES']:
                raise ValueError('Card catalog exceeds total byte limit')
            content = path.read_bytes()
            relative = Path(collection) / name
            files[relative] = content
            hashes[name] = hashlib.sha256(content).hexdigest()
        tabs = opposite_tabs(library, files, collection) if blocks else {}
        for card in cards:
            if card['id'] not in blocks:
                continue
            name = card['file'] + '.vector'
            content = (blocks[card['id']] + tabs.get(card['id'], '')).encode('utf-8')
            files[Path(collection) / name] = content
            hashes[name] = hashlib.sha256(content).hexdigest()
            library_bytes += len(content)
            total_bytes += len(content)
        if len(hashes) > LIMITS['LIBRARY_FILES'] or library_bytes > LIMITS['LIBRARY_BYTES']:
            raise ValueError('Card collection exceeds file-count or byte limit')
        if total_bytes > LIMITS['CATALOG_BYTES']:
            raise ValueError('Card catalog exceeds total byte limit')
        collections.append({'id': collection, 'cards': cards, 'files': hashes})
    return files, {'version': 1, 'collections': collections}


def stage(source, destination):
    """Atomically replace a generated runtime tree, never the source card tree."""
    source, destination = Path(source), Path(destination)
    src, dst = source.resolve(), destination.resolve()
    if src == dst or src in dst.parents or dst in src.parents:
        raise ValueError('Runtime card destination must be separate from source pacs.')
    files, inventory = runtime_files(source)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.cards-', dir=destination.parent) as temporary:
        fresh, backup = Path(temporary) / 'new', Path(temporary) / 'old'
        fresh.mkdir()
        for relative, content in files.items():
            path = fresh / relative; path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)
        old = destination.exists()
        if old:
            destination.rename(backup)
        try:
            fresh.rename(destination)
        except OSError:
            if old:
                backup.rename(destination)
            raise
    return inventory


def validate(destination, inventory, source=ROOT / 'pacs'):
    files, expected = runtime_files(source)
    if inventory != expected:
        raise ValueError('Card-pac inventory is missing or stale; regenerate prepared assets.')
    destination = Path(destination)
    for relative, content in files.items():
        path = destination / relative
        if path.is_symlink() or not path.is_file() or path.read_bytes() != content:
            raise ValueError(f'Missing or stale runtime card asset: cards/{relative}')
    paths = list(destination.rglob('*'))
    if any(p.is_symlink() for p in paths):
        raise ValueError('Symlinked runtime card asset.')
    actual = {p.relative_to(destination) for p in paths if p.is_file()}
    if actual != set(files):
        raise ValueError('Unexpected runtime card files (manuals/source bundles are not assets): ' +
                         ', '.join(str(p) for p in sorted(actual - set(files))))
    return set(files)
