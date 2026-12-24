#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The keyboard overlays as files.

The overlays View > Overlay offers are not compiled into the program: each is a
.nov file (doc/native/overlay-format.md; Face Editor edits them), and an index,
overlays.xml, lists them in menu order, a <family> per keyboard: the HP-41's
(41/), the Voyagers' (voyager/) and the HP-75's (75/). The menu shows
the family of the model in use. The source is nui/overlays, which is also the
runtime tree: the HP-41 .nov files are edited there,
tools/make_voyager_overlays.py writes the Voyager ones, this
script writes the index from them, and the packages ship the folder as a
top-level overlays/ (Windows and web) or assets/overlays (Android), where a user
can edit a file or add one.

    overlay_library.py index            write nui/overlays/overlays.xml
    overlay_library.py index --check    fail if it is stale
    overlay_library.py stage DEST       copy the runtime tree to DEST
    overlay_library.py check            print the menu the index makes

prepare_models.py stages overlays/ beside the calculators and records an
inventory (every file's SHA-256) in models.json as "overlays"; the Windows,
web and Android packagers call validate() and refuse a missing or stale tree.
"""
import hashlib
import re
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'nui/overlays'
INDEX = 'overlays.xml'
FAMILY_FOLDERS = {'41': '41', 'voyager': 'voyager', 'hp75': '75'}
TOP = {'41': ['alpha', 'alarm-catalog', 'stopwatch'],                 # in this order
       'voyager': ['aviation-pac', 'finance-pac']}                       # Aviation, then Finance
GROUPS = {'application-pacs': 'Application Pacs', 'other-hp-modules': 'Other HP Modules', '3rd-party': '3rd Party'}
# The models a Voyager overlay is for (the others of the family keep their own keyboard's legends).
MODELS = {'voyager/aviation-pac': '15c 15c-192',
          'voyager/finance-pac': '15c 15c-192'}
SHIPPED = ('.nov', '.xml', '.md')


def entries(src=SRC):
    """(family, file, group, name, models) in menu order: per family, the top-level files
    (for the HP-41: Alpha, Alarm Catalog, Stopwatch, then any other), then each group's, by
    file name."""
    def name(path):
        found = re.search(r'^name "([^"]*)"', path.read_text(encoding='utf-8'), re.M)
        return found.group(1) if found else path.stem
    rows = []
    for family, directory in FAMILY_FOLDERS.items():
        top = TOP.get(family, [])
        files = sorted((src / directory).glob('*.nov'), key=lambda p: (top.index(p.stem) if p.stem in top else len(top), p.name))
        for folder, group in [(None, None)] + list(GROUPS.items()):
            if folder:
                files = sorted((src / directory / folder).glob('*.nov'))
            for p in files:
                file = p.relative_to(src).as_posix()
                rows.append((family, file, group, name(p), MODELS.get(file[:-4])))
    return rows


def index_text(src=SRC):
    out = ['<?xml version="1.0" encoding="UTF-8"?>',
           '<!-- The keyboard overlays View > Overlay offers, a family per keyboard, in menu order',
           '     (README.md here). To add one, put its .nov file in its family\'s folder (or a',
           '     subfolder) and list it below; the menu shows the name statement of the file. -->',
           '<overlays version="2">']
    family = group = None
    for f, file, g, name, models in entries(src):
        if (f, g) != (family, group) and group:
            out.append('    </group>')
        if f != family:
            if family:
                out.append('  </family>')
            out.append(f'  <family name="{f}">')
            group = None
        if g != group and g:
            out.append(f'    <group name="{g}">')
        family, group = f, g
        pad = '      ' if g else '    '
        extra = f' models="{models}"' if models else ''
        out.append(f'{pad}<overlay file="{file}"{extra}/>   <!-- {name.replace("--", "-")} -->')
    if group:
        out.append('    </group>')
    if family:
        out.append('  </family>')
    out.append('</overlays>')
    return '\n'.join(out) + '\n'


def build(src=SRC):
    """The runtime tree {relative path: bytes}: the index, the .nov files and the README.
    Raises ValueError when the index is stale."""
    if not (src / INDEX).is_file() or (src / INDEX).read_text(encoding='utf-8') != index_text(src):
        raise ValueError(f'{(src / INDEX).relative_to(ROOT)} is stale: run tools/overlay_library.py index')
    return {p.relative_to(src).as_posix(): p.read_bytes()
            for p in sorted(src.rglob('*')) if p.is_file() and p.suffix in SHIPPED}


def inventory(files):
    return {'version': 1, 'files': {name: hashlib.sha256(data).hexdigest() for name, data in sorted(files.items())}}


def stage(destination):
    """Atomically replace DEST with the runtime tree; return its inventory."""
    destination = Path(destination)
    files = build()
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.overlays-', dir=destination.parent) as temporary:
        fresh, backup = Path(temporary) / 'new', Path(temporary) / 'old'
        for name, data in files.items():
            path = fresh / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        if destination.exists():
            destination.rename(backup)
        try:
            fresh.rename(destination)
        except OSError:
            if backup.exists():
                backup.rename(destination)
            raise
    return inventory(files)


def validate(destination, recorded):
    """The runtime files of a staged tree, as relative paths, after checking that
    models.json's inventory matches the current source and the staged files match
    it. Raises ValueError otherwise."""
    destination = Path(destination)
    files = build()
    if recorded != inventory(files):
        raise ValueError('Overlay inventory is missing or stale; regenerate prepared assets '
                         '(prepare_models.py stages overlays/ beside the calculators).')
    for name, data in files.items():
        path = destination / name
        if path.is_symlink() or not path.is_file() or path.read_bytes() != data:
            raise ValueError(f'Missing or stale overlay file: overlays/{name}')
    extra = {p.relative_to(destination).as_posix() for p in destination.rglob('*') if p.is_file()} - set(files)
    if extra:
        raise ValueError(f'Unexpected overlay files: {sorted(extra)[:3]}')
    return [Path(name) for name in sorted(files)]


def main(argv):
    if argv[1:2] == ['index']:
        text = index_text()
        if '--check' in argv:
            if not (SRC / INDEX).is_file() or (SRC / INDEX).read_text(encoding='utf-8') != text:
                sys.exit(f'{(SRC / INDEX).relative_to(ROOT)} is stale: run tools/overlay_library.py index')
            print(f'PASS {(SRC / INDEX).relative_to(ROOT)} lists every overlay')
        else:
            (SRC / INDEX).write_text(text, encoding='utf-8')
            print('wrote', (SRC / INDEX).relative_to(ROOT))
        return 0
    if len(argv) == 3 and argv[1] == 'stage':
        print(f'{argv[2]}: {len(stage(argv[2])["files"])} files')
        return 0
    if argv[1:] == ['check']:
        root = ET.fromstring(build()[INDEX])
        for family in root:
            print(f'[{family.get("name")}]')
            for node in family:
                if node.tag == 'group':
                    print(node.get('name'))
                    for o in node:
                        print('   ', o.get('file'))
                else:
                    print(node.get('file'), node.get('models') or '')
        return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
