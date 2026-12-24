#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate prepared calculator assets before Android builds and packaging."""
import argparse
import json
import re
import sys
from pathlib import Path
from card_pac_assets import validate as validate_card_pacs

ROOT = Path(__file__).resolve().parents[1]


def fail(message):
    raise ValueError(message)


def flat_name(name):
    return isinstance(name, str) and name not in ('', '.', '..') and not any(
        ord(c) < 32 or c in '/\\:' for c in name)


def kml_references(text, words=('image', 'bitmap')):
    """Quoted file names after the given KML keywords (images by default)."""
    # Match quoted strings before comments: '#' inside a filename is literal.
    tokens = re.findall(r'"[^"\n]*"|#[^\n]*|[A-Za-z]+|[^\s]', text)
    tokens = [token for token in tokens if not token.startswith("#")]
    return {tokens[i + 1][1:-1] for i, token in enumerate(tokens[:-1])
            if token.lower() in words and tokens[i + 1].startswith('"')}


def image_references(path):
    return kml_references(path.read_text())


def face_references(text):
    """Font files an adaptive face names (native/face.c: font STYLE "FILE")."""
    return set(re.findall(r'^[ \t]*font[ \t]+\S+[ \t]+"([^"\n]+)"', text, re.M))


def skin_files(kml_text, read):
    """Every file a skin needs beside its KML: images and bitmaps, an adaptive
    face and the fonts that face names. read(name) returns a sibling's text, or
    None when it is missing (then its fonts cannot be listed)."""
    files = kml_references(kml_text)
    for face in kml_references(kml_text, ('face',)):
        files.add(face)
        text = read(face)
        if text is not None:
            files |= face_references(text)
    return files


def loader_models():
    """The models the program loader supports (native/program_loader.c's
    profile table): an APK with any of them must carry the Program Library."""
    text = (ROOT / 'native/program_loader.c').read_text()
    table = text[text.index('profiles[] = {'):]
    table = table[:table.index('};')]
    return {m for names in re.findall(r'\{"([a-z0-9 ]+)",', table) for m in names.split()}


def validate_assets(root, catalog=ROOT / 'nui'):
    """Return required relative files, or raise ValueError with an actionable cause."""
    root, catalog = Path(root), Path(catalog)
    # Firmware of its model, not a model (tools/prepare_models.py RETIRED_MODELS).
    from prepare_models import RETIRED_MODELS
    ids = [p.stem for p in catalog.rglob('*.kml') if p.stem not in RETIRED_MODELS]
    if not ids or len(ids) != len(set(ids)):
        fail('Canonical KML catalog is empty or has duplicate model IDs.')
    try:
        document = json.loads((root / 'models.json').read_text())
    except (OSError, ValueError) as ex:
        fail(f'Cannot read prepared models.json: {ex}')
    if not isinstance(document, dict) or document.get('failures') != {}:
        fail('Prepared manifest has failures or is malformed.')
    models = document.get('models')
    if not isinstance(models, list) or any(not isinstance(m, dict) for m in models):
        fail('Prepared model list is malformed.')
    actual = [m.get('id') for m in models]
    if any(not isinstance(i, str) for i in actual) or len(actual) != len(set(actual)):
        fail('Prepared manifest has invalid or duplicate model IDs.')
    if set(actual) != set(ids):
        fail(f'Prepared model catalog differs: missing {sorted(set(ids)-set(actual))}; '
             f'unexpected {sorted(set(actual)-set(ids))}.')
    required = {Path('models.json')}

    def file(relative):
        if not (root / relative).is_file():
            fail(f'Missing prepared asset: {relative}')
        required.add(relative)

    def skin(folder, model):
        kml = folder / (model + '.kml')
        file(kml)
        file(folder / (model + '.ncd'))
        try:
            references = image_references(root / kml)
        except (OSError, UnicodeError) as ex:
            fail(f'Cannot read {kml}: {ex}')
        for name in references:
            if not flat_name(name):
                fail(f'Non-flat image reference in {kml}: {name!r}')
            file(folder / name)
        return references

    def adaptive_skin(name, adaptive, variant='adaptive'):
        # The adaptive vector face (doc/native/adaptive-skins.md) is offered by
        # every frontend from this manifest entry, so all of its files ship.
        folder = Path(name + '-' + variant)
        if adaptive is None:
            if (root / folder).exists():
                fail(f'{folder}: present but models.json offers no {variant} skin; regenerate assets.')
            return
        if not isinstance(adaptive, dict) or adaptive.get('variant') != variant:
            fail(f'{name}: malformed {variant} skin entry.')
        listed = adaptive.get('files')
        if not isinstance(listed, list) or any(not flat_name(f) for f in listed):
            fail(f'{name}: invalid adaptive file manifest.')
        file(folder / (name + '.kml'))
        file(folder / (name + '.ncd'))

        def read(entry):
            path = root / folder / entry
            return path.read_text() if flat_name(entry) and path.is_file() else None
        try:
            needed = skin_files((root / folder / (name + '.kml')).read_text(), read)
        except (OSError, UnicodeError) as ex:
            fail(f'Cannot read {folder / (name + ".kml")}: {ex}')
        if not kml_references((root / folder / (name + '.kml')).read_text(), ('face',)):
            fail(f'{folder}: adaptive KML names no face.')
        for entry in sorted(needed):
            if not flat_name(entry):
                fail(f'Non-flat reference in {folder}: {entry!r}')
        expected = needed | {name + '.kml', name + '.ncd'}
        if not expected.issubset(set(listed)):
            fail(f'{folder}: manifest omits required files {sorted(expected - set(listed))}.')
        for entry in listed:
            file(folder / entry)
        if (root / canonical[name] / (name + '.ncd')).read_bytes() != (root / folder / (name + '.ncd')).read_bytes():
            fail(f'{folder}: NCD differs from canonical model; regenerate assets.')

    def appearance_variants(name, model):
        # Faces of the same model, checked like the adaptive
        # skin they accompany.
        for entry in model.get('appearance_variants') or []:
            if isinstance(entry, dict):
                adaptive_skin(name, entry, entry.get('variant'))

    # 0.16: a model with "stock": false ships only its adaptive
    # faces (tools/adaptive_only.py): no <model>/ folder and no bitmap
    # variants, and its adaptive NCD is the canonical one. Every other model
    # keeps the stock skin and exactly one orientation variant.
    canonical = {}
    for model in models:
        name = model['id']
        stock = model.get('stock', True)
        if not isinstance(stock, bool):
            fail(f'{name}: malformed "stock" flag.')
        canonical[name] = Path(name) if stock else Path(name + '-adaptive')
        if not stock:
            if model.get('adaptive') is None:
                fail(f'{name}: "stock": false but no adaptive face; nothing of it would ship.')
            if model.get('variants'):
                fail(f'{name}: "stock": false but bitmap variants listed.')
            shipped = {name + '-adaptive'} | \
                {name + '-' + v.get('variant') for v in model.get('appearance_variants') or [] if isinstance(v, dict)}
            for folder in [Path(name)] + [p.relative_to(root) for p in sorted(root.glob(name + '-*'))
                                           if p.is_dir() and p.name not in shipped]:
                if (root / folder).exists() and (root / folder / (name + '.kml')).exists():
                    fail(f'{folder}: a bitmap skin of {name} is present but models.json says "stock": false.')
            file(canonical[name] / (name + '.ncd'))

    for model in models:
        name = model['id']
        if not model.get('stock', True):
            adaptive_skin(name, model.get('adaptive'))
            default = model.get('default_skin')
            if default != model['adaptive'].get('variant'):
                fail(f'{name}: default_skin must be its adaptive face, not {default!r}.')
            appearance_variants(name, model)
            continue
        skin(Path(name), name)
        variants = model.get('variants')
        # Exactly one generated orientation variant; any further entries are
        # other skins of the model (<model>-<skin>, e.g. the later HP-35),
        # checked the same way.
        orientations = [v for v in variants or [] if isinstance(v, dict) and v.get('variant') in ('portrait', 'landscape')]
        if not isinstance(variants, list) or len(orientations) != 1:
            fail(f'{name}: expected one generated orientation variant; regenerate assets.')
        for variant in variants:
            if (not isinstance(variant, dict) or variant.get('model') != name or
                    not isinstance(variant.get('variant'), str) or not re.fullmatch(r'[a-z0-9]+', variant['variant'])):
                fail(f'{name}: malformed variant.')
            folder = Path(name + '-' + variant['variant'])
            references = skin(folder, name)
            listed = variant.get('files')
            if not isinstance(listed, list) or any(not flat_name(f) for f in listed):
                fail(f'{name}: invalid variant file manifest.')
            expected = references | {name + '.kml', name + '.ncd'}
            if not expected.issubset(set(listed)):
                fail(f'{folder}: manifest omits required files {sorted(expected-set(listed))}.')
            for entry in listed:
                file(folder / entry)
            if (root / canonical[name] / (name + '.ncd')).read_bytes() != (root / folder / (name + '.ncd')).read_bytes():
                fail(f'{folder}: NCD differs from canonical model; regenerate assets.')
        adaptive_skin(name, model.get('adaptive'))
        # Appearance variants: faces of the same model,
        # checked like the adaptive skin they accompany.
        appearance_variants(name, model)
        # 0.16: the default skin is the adaptive face where there is
        # one, else the stock skin, and it is a skin the model offers.
        default = model.get('default_skin')
        offered = {''} | {v.get('variant') for v in model.get('variants') or []} | \
            ({model['adaptive'].get('variant')} if model.get('adaptive') else set())
        if default is None:
            fail(f'{name}: models.json gives no default_skin; regenerate assets.')
        elif default not in offered:
            fail(f'{name}: default_skin {default!r} is not one of its skins.')
        elif model.get('adaptive') and default != model['adaptive'].get('variant'):
            fail(f'{name}: default_skin must be its adaptive face, not {default!r}.')
    if {'65', '67', '97'} & set(ids):
        validate_card_pacs(root.parent / 'cards', document.get('card_pacs'), catalog.parent / 'pacs')
    if loader_models() & set(ids):
        from program_library import validate as validate_program_library
        validate_program_library(root.parent / 'programs', document.get('program_library'))
    from package_native import OVERLAY_MODELS
    if any(OVERLAY_MODELS.match(i) for i in ids):    # the keyboard overlays
        from overlay_library import validate as validate_overlays
        validate_overlays(root.parent / 'overlays', document.get('overlays'))
    return required


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets', type=Path, default=ROOT / 'android/app/src/main/assets/calculators')
    args = parser.parse_args()
    try:
        files = validate_assets(args.assets)
    except (ValueError, OSError) as ex:
        parser.exit(1, f'Calculator assets are incomplete or stale: {ex}\n'
                    'From the repository root, prepare host tools, then run:\n'
                    '  python3 tools/prepare_models.py --output android/app/src/main/assets/calculators '
                    '--tools build/native-small\n'
                    '(Use --tools with the directory containing built uasm and build_ncd.)\n')
    print(f'Calculator asset validation passed ({len(files)} required files).')


if __name__ == '__main__':
    main()
