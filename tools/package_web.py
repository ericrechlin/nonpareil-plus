#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Package a prebuilt browser runtime and validated calculator assets."""
import argparse
import hashlib
import importlib.util
import json
from release_notices import app_notices, verify_archive
import core_photos
from pathlib import Path
import re
import sys
import tempfile
import zipfile
from release_zip import write_zip
from verify_android_assets import validate_assets
from card_pac_assets import validate as validate_card_pacs
from program_library import validate as validate_program_library
from package_native import keyboard_overlays
from runtime_layout import runtime_files
from native_version import asset_names

ROOT = Path(__file__).resolve().parents[1]
RUNTIME = ('index.html', 'favicon.ico', 'app.js', 'style.css', 'version.js', 'nonpareil_js.js', 'nonpareil_js.wasm',
           'card-reader-worker.js',
           'HPprinter.ttf', 'DejaVuSansMono.ttf', 'serve.py')   # the HP printer font paper style (175); third_party/hpprinter for provenance
# Required in every package; the rest of calculators/modules (every HP-41
# module prepare_models.py stages) is packaged too.
MODULES = ('82143a.mod', 'HPIL.MOD', 'IR-PRINT.MOD', 'MODULES-provenance.md')
README = '''nonpareil-web

Extract this entire archive, then serve its directory:

    python3 serve.py

Open http://127.0.0.1:8765/ in a modern browser. Opening index.html directly
with file:// does not work. Keep the calculators, faceplates, modules, overlays, cards and programs directories beside index.html.
The keyboard overlays (HP-41, HP-15C) are files in overlays (overlays/README.md); edit them or add one there.
Extract optional faceplate ZIPs beside index.html, then reload to see their styles.
The faceplate pacs in this archive are already listed in models.json, so static hosts show them too.
The included server discovers these packs.
Classic and Photo also appear on static hosts after a reload. Open ?debug=pacs to see discovery details in About.
For other pacs on static hosts run python3 serve.py --index-pacs after installing or removing them.
Select the calculator and choose its style. To uninstall, remove the pack's directory
from faceplate-pacs and reload. A missing skin falls back to the bundled face.
Sound requires pressing the Sound button. Save downloads calculator state;
keep downloaded files to preserve your work across browser sessions.

SHA256SUMS lists every packaged file except itself. Verify with:

    sha256sum -c SHA256SUMS

The page also reads SHA256SUMS to ask for each file by its hash, so after you
replace a release with a newer one, a browser picks up every changed file with
one reload, however long the web server lets it cache files. To update a site,
replace all of its files together, SHA256SUMS included. Files in overlays and
faceplate-pacs, where you add your own, are checked for changes on every load.

See COPYING, CREDITS and LICENSES for licensing. The matching source
distribution contains the firmware and artwork provenance. Distribute it
alongside this runtime archive as required by its licenses.
'''


def payload(build, calculators, source=ROOT):
    """The files the Web ZIP will hold, as {archive name: source path}, before
    README.txt and SHA256SUMS. Raises ValueError for anything missing."""
    build, calculators, source = map(Path, (build, calculators, source))
    required = validate_assets(calculators, source / 'nui')
    files = {}

    def add(path, name):
        if not path.is_file():
            raise ValueError(f'Missing release file: {path}')
        files[name] = path

    for name in RUNTIME:
        add(build / name, name)
    document = json.loads((calculators / 'models.json').read_text())
    files.update(runtime_files(calculators, required))
    inventory = document.get('card_pacs')
    if inventory is not None:
        cards = calculators.parent / 'cards'
        for relative in sorted(validate_card_pacs(cards, inventory, source / 'pacs')):
            add(cards / relative, 'cards/' + relative.as_posix())
    # The Program Library (tools/program_library.py): required, like the card libraries.
    for relative in validate_program_library(calculators.parent / 'programs', document.get('program_library')):
        add(calculators.parent / 'programs' / relative, 'programs/' + relative.as_posix())
    # The keyboard overlays: the page reads overlays/overlays.xml.
    for relative in keyboard_overlays(calculators, document):
        add(calculators.parent / 'overlays' / relative, 'overlays/' + relative.as_posix())
    for name in MODULES:
        add(calculators / 'modules' / name, 'modules/' + name)
    files.update(app_notices("web", source, build))
    return files


def bundle_pacs(files, pacs, source=ROOT):
    """Add each faceplate pac ZIP's faceplate-pacs/ tree, and list its faces in
    models.json as serve.py --index-pacs does. A static host such as Apache
    never runs serve.py, so a pac that models.json does not list is not offered."""
    spec = importlib.util.spec_from_file_location('nonpareil_serve', Path(source) / 'web' / 'serve.py')
    serve = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(serve)
    with tempfile.TemporaryDirectory() as scratch:
        root = Path(scratch)
        for pac in pacs:
            with zipfile.ZipFile(pac) as archive:
                for info in archive.infolist():
                    name = info.filename
                    if info.is_dir():
                        continue
                    parts = name.split('/')
                    if parts[0] != 'faceplate-pacs' or len(parts) < 3 or '..' in parts or '' in parts:
                        raise ValueError(f'{pac}: {name} is not under faceplate-pacs/<pac>/')
                    if name in files:
                        raise ValueError(f'{pac}: {name} is already packaged')
                    data = archive.read(info)
                    files[name] = data
                    (root / name).parent.mkdir(parents=True, exist_ok=True)
                    (root / name).write_bytes(data)
        catalog = json.loads(files['models.json'])
        serve.with_faceplates(root, catalog)
        if not any(v.get('pac') for m in catalog['models'] for v in m.get('variants', [])):
            raise ValueError('no faceplate pac face was indexed')
        files['models.json'] = (json.dumps(catalog, indent=2) + '\n').encode()


# The files index.html names. A host may let browsers keep them for days without asking
# (Apache commonly sends max-age=604800 for scripts, styles and icons). The page names each one
# with its content hash, so the release's own copies load after one reload; app.js does the same
# for every other file through SHA256SUMS.
PAGE_FILES = ('style.css', 'favicon.ico', 'version.js', 'app.js')


def stamp_page(files):
    page = files['index.html'].decode()
    for name in PAGE_FILES:
        pattern = re.compile(r'((?:src|href)=")' + re.escape(name) + '(")')
        page, count = pattern.subn(lambda match: match[1] + name + '?v=' +
                                   hashlib.sha256(files[name]).hexdigest()[:16] + match[2], page)
        if count != 1:
            raise ValueError(f'index.html must name {name} once; found {count}')
    files['index.html'] = page.encode()


def package(build, calculators, output, source=ROOT, pacs=()):
    output = Path(output)
    files = {name: path if isinstance(path, bytes) else path.read_bytes()
             for name, path in payload(build, calculators, source).items()}
    if pacs:
        bundle_pacs(files, pacs, source)
    files['README.txt'] = README.encode()
    stamp_page(files)
    files['SHA256SUMS'] = ''.join(
        f'{hashlib.sha256(data).hexdigest()}  {name}\n'
        for name, data in sorted(files.items())).encode()
    write_zip(output, files, kind='web', root=source, executables={'serve.py'}, level=9)
    verify_archive(output, app_notices("web", source, build))
    try:
        core_photos.check(output)
    except ValueError:
        output.unlink()
        raise
    return len(files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--calculators', type=Path, required=True)
    parser.add_argument('--output', type=Path, default=None,
                        help='output ZIP (default: dist/<versioned>-web.zip, '
                             'named from VERSION)')
    parser.add_argument('--source-root', type=Path, default=ROOT,
                        help='Matching source checkout for catalog, licenses and provenance')
    parser.add_argument('--pac', type=Path, action='append', default=[],
                        help='a faceplate pac ZIP (faceplate-pacs/<id>/...) to bundle and list in models.json')
    args = parser.parse_args()
    try:
        output = args.output
        if output is None:
            output = args.source_root / 'dist' / asset_names(args.source_root)['web']
        count = package(args.build, args.calculators, output, args.source_root, args.pac)
    except (ValueError, OSError) as error:
        parser.exit(1, f'Cannot package WebAssembly release: {error}\n')
    print(f'Packaged {count} files: {output}')


if __name__ == '__main__':
    main()
