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
from web_assets import named

ROOT = Path(__file__).resolve().parents[1]
RUNTIME = ('index.html', 'favicon.ico', 'app.js', 'style.css', 'version.js', 'nonpareil_js.js', 'nonpareil_js.wasm',
           'app.webmanifest', 'icon-192.png', 'icon-512.png', 'icon-maskable.png', 'apple-touch-icon.png',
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
On models with sound, Settings > Play calculator beeps is on by default.
Click, tap or press a key to let the browser start audio.
Save downloads calculator state. Keep downloaded files to preserve your work
across browser sessions.

To install Nonpareil+ in its own window, open the site over HTTPS or on
localhost and use Install in Chrome or Add to Home Screen in Safari.
Serve .webmanifest files as application/manifest+json. Keep the server available.
In the same Chrome profile the app shares the site's saves. Close the other
window before editing. An iPhone Home Screen app starts with separate storage.
Use Save state as in Safari and Open state in the app to bring your work across.

SHA256SUMS lists every packaged file except itself. Verify with:

    sha256sum -c SHA256SUMS

The page names its scripts, style and list of calculator files by their content.
Keep those names when uploading the archive. Replace the whole site together.
If a browser still has an older page and its files are gone, reload the page.
The editable catalog, overlays and faceplate pacs are read again on each load.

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
    files.update(runtime_files(calculators, required, target='web'))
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


PAGE_FILES = ('style.css', 'favicon.ico', 'version.js', 'app.js', 'app.webmanifest', 'apple-touch-icon.png')


def checksums(files):
    return ''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n'
                   for name, data in sorted(files.items())).encode()


def stamp_page(files):
    """The page pins the list it was built with. A cached page can load its own
    files or report a missing file, even on a host that ignores URL queries."""
    font = 'DejaVuSansMono.ttf'
    files['style.css'] = files['style.css'].replace(font.encode(), named(font, files[font]).encode())
    for icon in ('icon-192.png', 'icon-512.png', 'icon-maskable.png'):
        files['app.webmanifest'] = files['app.webmanifest'].replace(icon.encode(), named(icon, files[icon]).encode())
    # Keep the logical paths used by KML and by the virtual filesystem in the list.
    # The card, program and module libraries have public filenames of their own.
    assets = {name: data for name, data in files.items()
              if name in RUNTIME and name not in ('serve.py', 'index.html') or
              name.startswith(('calculators/', 'faceplates/', 'modules/', 'cards/', 'programs/'))}
    listing = checksums(assets)
    digest = hashlib.sha256(listing).hexdigest()
    files[named('assets.txt', listing)] = listing
    # serve.py and --index-pacs may add faces to this catalog.
    catalog = json.loads(files['models.json'])
    catalog['web_assets'] = digest
    files['models.json'] = (json.dumps(catalog, indent=2) + '\n').encode()
    page = files['index.html'].decode()
    for name in PAGE_FILES:
        pattern = re.compile(r'((?:src|href)=")' + re.escape(name) + '(")')
        extra = f' data-assets="{digest}"' if name == 'app.js' else ''
        page, count = pattern.subn(lambda match: match[1] + named(name, files[name]) + match[2] + extra, page)
        if count != 1:
            raise ValueError(f'index.html must name {name} once; found {count}')
    files['index.html'] = page.encode()
    for name, data in assets.items():
        if name in RUNTIME or name.startswith(('calculators/', 'faceplates/')):
            files[named(name, data)] = files.pop(name)


def package(build, calculators, output, source=ROOT, pacs=()):
    output = Path(output)
    files = {name: path if isinstance(path, bytes) else path.read_bytes()
             for name, path in payload(build, calculators, source).items()}
    if pacs:
        bundle_pacs(files, pacs, source)
    files['README.txt'] = README.encode()
    stamp_page(files)
    files['SHA256SUMS'] = checksums(files)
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
