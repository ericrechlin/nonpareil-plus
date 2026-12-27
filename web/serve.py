#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Serve a Nonpareil+ web directory and list the faceplate pacs installed beside it."""
import argparse
from functools import partial
from http import HTTPStatus
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import io
import json
import xml.etree.ElementTree as ET
from pathlib import Path
import re
from urllib.parse import quote, unquote, urlsplit


def face_traits(kml):
    # KML background bounds describe the visible window of an image atlas.
    # Without bounds, the whole face description or PNG defines the canvas.
    source = kml.read_text(encoding='latin1')
    faces = re.findall(r'(?m)^[ \t]*face\s+"([\w.-]+)"', source)
    if len(faces) > 1:
        return True, 'Follows Rotation'
    direction = re.search(r'(?m)^[ \t]*orientation\s+"(horizontal|vertical)"', source)
    if direction:
        return bool(faces), direction[1].title()
    if faces:
        with (kml.parent / faces[0]).open('rb') as stream:
            header = stream.read(65536).decode('latin1')
    else:
        background = re.search(r'(?ms)^\s*background\b(.*?)^\s*end\b', source)
        header = background[1] if background else ''
    size = re.search(r'(?m)^\s*size\s+(\d{1,6})\s+(\d{1,6})\b', header)
    if size:
        width, height = map(int, size.groups())
    else:
        image = re.search(r'(?m)^\s*image\s+"([\w-][\w.-]*\.png)"', source, re.I)
        if not image:
            raise ValueError('Missing face dimensions')
        with (kml.parent / image[1]).open('rb') as stream:
            png = stream.read(24)
        if len(png) < 24 or png[:8] != b'\x89PNG\r\n\x1a\n' or png[12:16] != b'IHDR':
            raise ValueError('Invalid PNG header')
        width, height = int.from_bytes(png[16:20], 'big'), int.from_bytes(png[20:24], 'big')
    return bool(faces), 'Horizontal' if width >= height else 'Vertical'


def kml_label(kml, keys=('label', 'title')):
    """The KML's Variant menu label (its global label, else its title), as Win32 names it."""
    source = kml.read_text(encoding='utf-8', errors='replace')
    for key in keys:
        found = re.search(r'(?m)^[ \t]*' + key + r'[ \t]+"([^"\n]{1,120})"', source)
        if found:
            return found[1]
    return None


# Versioned ZIP extraction folders use dotted integers. Their manifest's
# version denotes the file format and stays at 1 across releases.
PAC_WRAPPER = re.compile(r'(nonpareil-faceplates-(?:classic|photo)-)(\d+(?:\.\d+)+)')


def pac_folder_order(path):
    name = path.name
    match = PAC_WRAPPER.fullmatch(name)
    if match:
        version = tuple(-int(part) for part in match[2].split('.'))
        # A longer version with the same prefix comes first as well.
        return True, match[1], (*version, 1)
    return name != 'faceplate-pacs', name, ()


def pac_roots(directory):
    """Look beside the application and one ZIP extraction folder down."""
    def folders(parent):
        try:
            return sorted((p for p in parent.iterdir() if p.is_dir() and not p.is_symlink()),
                          key=pac_folder_order)
        except OSError:
            return []
    reserved = {'faceplates', 'calculators', 'modules', 'programs', 'cards', 'overlays', 'licenses'}
    for child in folders(directory):
        if child.name.lower() in reserved or child.name.startswith('.'):
            continue
        yield child
        for wrapper in folders(child):
            if wrapper.name.lower() == 'faceplate-pacs':
                yield wrapper
            elif child.name.lower() == 'faceplate-pacs' and not (wrapper/'manifest.xml').is_file():
                yield from (p for p in folders(wrapper) if p.name.lower() == 'faceplate-pacs')


# The faceplate pacs shipped beside a release, found in a renamed folder or one folder above too.
KNOWN_PACS = ('classic', 'photo')


def merge_manifest(path, url, models, public_files=None):
    try:
        if path.stat().st_size > 65536:
            return
        manifest = ET.parse(path).getroot()
    except (ET.ParseError, OSError):
        return
    pac = manifest.get('id', '')
    if (manifest.tag != 'faceplate-pac' or manifest.get('version') != '1' or
            not re.fullmatch(r'[a-z0-9]{1,24}', pac) or
            (pac not in KNOWN_PACS and pac != path.parent.name)):
        return
    if public_files is not None:
        if pac not in KNOWN_PACS or path.resolve() != path:
            return
        public_files['/' + url + '/manifest.xml'] = path
    for face in manifest.findall('face'):
        model = face.get('model')
        if model not in models or not re.fullmatch(r'[a-z0-9]{1,24}', model):
            continue
        variant = 'pac-' + pac
        kml = path.parent / (model + '-' + pac) / (model + '.kml')
        if public_files is not None and kml.resolve() != kml:
            continue
        choices = models[model].setdefault('variants', [])
        if kml.is_file() and all(v['variant'] != variant for v in choices):
            try:
                adaptive, rotation = face_traits(kml) if kml.stat().st_size <= 1024 * 1024 else (False, None)
            except (OSError, ValueError):
                # Preserve version-one discovery for older KML dialects.
                adaptive, rotation = False, None
            choices.append(dict(model=model, variant=variant, pac=pac, folder=kml.parent.name,
                                pac_path=url,
                                adaptive_face=adaptive, rotation=rotation,
                                display_label=manifest.get('title', pac),
                                files=sorted(p.name for p in kml.parent.iterdir() if p.is_file()
                                             and re.fullmatch(r'[A-Za-z0-9_-][A-Za-z0-9_.-]{0,127}', p.name)
                                             and p.suffix.lower() in ('.png', '.face', '.ttf'))))
            base = choices[-1]
            # A pac's optional variants: another KML beside the base one, sharing its faces and fonts
            # (Win32's np_known_pac_variants). The Variant menu names each by its KML label.
            for child in face.findall('variant'):
                name = child.get('id', '')
                other = kml.parent / f'{model}-{name}.kml'
                if (not re.fullmatch(r'[a-z0-9]{1,24}', name) or not other.is_file() or
                        other.stat().st_size > 1024 * 1024 or
                        (public_files is not None and other.resolve() != other)):
                    continue
                base.setdefault('variant_label', kml_label(kml, ('label',)) or 'Default')
                choices.append(dict(base, variant=f'{variant}-{name}', kml=other.name, pac_variant=name,
                                    pac_base=variant, display_label=kml_label(other) or name))
                choices[-1].pop('variant_label', None)
            if public_files is not None:
                kmls = [kml.name] + [v['kml'] for v in choices if v.get('pac_base') == variant]
                for name in [*kmls, *base['files']]:
                    asset = kml.parent / name
                    if asset.resolve() == asset:
                        public_files['/' + url + '/' + kml.parent.name + '/' + name] = asset


def with_faceplates(directory, catalog, nearby_files=None):
    """Merge installed version-one pacs with the current host catalog."""
    models = {m['id']: m for m in catalog['models']}
    for model in models.values():
        model['variants'] = [v for v in model.get('variants', []) if 'pac' not in v]
    roots = list(pac_roots(directory))
    catalog['faceplate_search'] = list(dict.fromkeys(['faceplate-pacs/'] +
        [p.relative_to(directory).as_posix() + '/' for p in roots]))
    for path in (p for root in roots for p in sorted(root.glob('*/manifest.xml'))):
        url = quote(path.parent.relative_to(directory).as_posix())
        merge_manifest(path, url, models)
    if nearby_files is not None:
        # The app may be inside a ZIP wrapper. Publish only the known
        # sibling pac paths and keep an explicit --directory boundary.
        hints = []
        for pac in KNOWN_PACS:
            if any(v.get('pac') == pac for m in models.values() for v in m['variants']):
                continue
            url = f'faceplate-pacs/{pac}'
            path = directory.resolve().parent / url / 'manifest.xml'
            if path.is_file() and path.resolve() == path:
                merge_manifest(path, url, models, nearby_files)
                if '/' + url + '/manifest.xml' in nearby_files:
                    hints.append('../' + url + '/manifest.xml')
        if hints:
            catalog['faceplate_hint'] = 'Installed one folder above the application at ' + ', '.join(hints) + '.'
    return catalog


class NonpareilHandler(SimpleHTTPRequestHandler):
    extensions_map = {**SimpleHTTPRequestHandler.extensions_map, '.webmanifest': 'application/manifest+json'}

    def translate_path(self, path):
        candidate = self.server.nearby_files.get(unquote(urlsplit(path).path))
        if candidate is not None and candidate.is_file() and candidate.resolve() == candidate:
            return str(candidate)
        return super().translate_path(path)

    def send_head(self):
        url = urlsplit(self.path)
        path = unquote(url.path)
        prefix = unquote(self.server.app_prefix)
        if not path.startswith(prefix):
            return super().send_head()
        path = '/' + path[len(prefix):]
        app = Path(self.directory) / prefix.strip('/')
        if path == '/models.json' and (app / 'models.json').is_file():
            catalog = json.loads((app / 'models.json').read_bytes())
            nearby = {}
            with_faceplates(app, catalog, nearby if self.server.check_nearby else None)
            self.server.nearby_files = nearby
            data = json.dumps(catalog).encode()
            self.send_response(HTTPStatus.OK)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(data)))
            self.send_header('Cache-Control', 'no-store')
            self.send_header('X-Nonpareil-Pacs-Scanned', '1')
            self.end_headers()
            return io.BytesIO(data)
        return super().send_head()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('port', nargs='?', type=int, default=8765)
    parser.add_argument('--bind', default='127.0.0.1')
    parser.add_argument('--directory', type=Path)
    parser.add_argument('--index-pacs', action='store_true',
                        help='refresh models.json for a static host, then exit')
    args = parser.parse_args()
    check_nearby = args.directory is None
    if check_nearby:
        args.directory = Path(__file__).resolve().parent
    app = args.directory
    if not any((app/name).is_file() for name in ('models.json','calculators/models.json')):
        nested = [p.parent for p in app.glob('*/models.json') if (p.parent/'index.html').is_file()]
        if len(nested) != 1:
            parser.error('Choose the directory containing the web application with --directory.')
        app = nested[0]
    path = app / 'models.json'
    if not path.is_file():
        path = app / 'calculators/models.json'
    catalog = json.loads(path.read_bytes())
    if args.index_pacs:
        if catalog.get('layout_version') != 1:
            parser.error('Static indexing requires the split runtime layout.')
        import tempfile
        with tempfile.NamedTemporaryFile(mode='w', dir=app, delete=False) as temp:
            json.dump(with_faceplates(app, catalog), temp, indent=2)
            temp.write('\n')
        target = Path(temp.name)
        target.chmod(path.stat().st_mode)
        target.replace(path)
        return
    handler = partial(NonpareilHandler, directory=args.directory)
    with ThreadingHTTPServer((args.bind, args.port), handler) as server:
        server.nearby_files = {}
        server.check_nearby = check_nearby
        server.app_prefix = '/' if app == args.directory else '/' + quote(app.name) + '/'
        print(f'Serving Nonpareil at http://{args.bind}:{server.server_port}{server.app_prefix}', flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == '__main__':
    main()
