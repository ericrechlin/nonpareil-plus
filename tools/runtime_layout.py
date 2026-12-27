# SPDX-License-Identifier: GPL-2.0-or-later
"""Map validated preparation files into the distributable calculator and faceplate trees."""
import argparse
import json
from pathlib import Path
import shutil

from adaptive_only import ship
from verify_android_assets import flat_name, validate_assets


def runtime_files(prepared, required, *, only=None, target=None):
    if only is False:
        # Development builds retain the complete artwork (including stock switch sprites).
        required = set(required)
        for kml in prepared.glob('*/*.kml'):
            required.update(p.relative_to(prepared) for p in kml.parent.iterdir() if p.is_file())
    inputs = ship(required, prepared, only)
    manifest = inputs.pop(Path('models.json'))
    document = json.loads(manifest if isinstance(manifest, bytes) else manifest.read_bytes())
    files = {}
    firmware = {m['id']: set() for m in document['models']}
    for model in document['models']:
        ident = model['id']
        faces = [model.get('adaptive'),
                 *model.get('variants', []), *model.get('appearance_variants', [])]
        for face in filter(None, faces):
            face['model'] = ident
            face['files'] = [f for f in face['files'] if not f.endswith('.ncd')]
    for relative, source in sorted(inputs.items()):
        folder, name = relative.parts
        if folder == 'modules':
            destination = relative
        elif relative.suffix == '.ncd':
            # The KML basename is the model ID, including on multi-firmware machines.
            kml, = (prepared / folder).glob('*.kml')
            destination = Path('calculators', kml.stem, name)
            firmware[kml.stem].add(name)
            previous = files.get(destination)
            if previous:
                if previous.read_bytes() != source.read_bytes():
                    raise ValueError(f'Conflicting firmware for {destination}: {source} and {previous}')
                continue
        else:
            destination = Path('faceplates') / relative
        files[destination] = source
    modules = document.get('modules', [])
    if not isinstance(modules, list) or not all(flat_name(name) for name in modules):
        raise ValueError('Invalid module list in models.json')
    for name in modules:
        if not (prepared / 'modules' / name).is_file():
            raise ValueError('Missing release module: ' + name)
    for module in (prepared / 'modules').glob('*'):
        if module.is_file():
            files[Path('modules', module.name)] = module
    for model in document['models']:
        model['firmware'] = sorted(firmware[model['id']])
        # The ROMs a model loads beside its NCD (the HP-75C's roms/, src/proc_capricorn.c):
        # the web fetches them by this list, Android copies the folder.
        roms = prepared / model['id'] / 'roms'
        if roms.is_dir():
            names = sorted(rom.name for rom in roms.iterdir() if rom.is_file())
            for name in names:
                if not flat_name(name):
                    raise ValueError(f'Invalid ROM file name: {roms / name}')
                files[Path('calculators', model['id'], 'roms', name)] = roms / name
            model['roms'] = names
    document['layout_version'] = 1
    if target != 'web':
        from prepare_models import variant_lines
        files[Path('faceplates/variants.txt')] = variant_lines(document['models']).encode()
    if target in ('windows', 'linux', 'macos'):
        # After validation, desktop menus scan the folders. Only the card library
        # reads this file, to give bundled collections priority over extra ones.
        collections = [{'id': c['id']} for c in document['card_pacs']['collections']]
        catalog = json.dumps({'card_pacs': {'collections': collections}}, separators=(',', ':'))
    else:
        catalog = json.dumps(document, indent=2) + '\n'
    files[Path('models.json')] = catalog.encode()
    return {path.as_posix(): value for path, value in files.items()}


def stage(prepared, destination, only=None):
    from prepared_tree import begin, commit, abandon
    files = runtime_files(prepared, validate_assets(prepared), only=only)
    dest = begin(destination)
    try:
        for name, value in files.items():
            path = dest / name
            path.parent.mkdir(parents=True, exist_ok=True)
            if isinstance(value, bytes):
                path.write_bytes(value)
            else:
                shutil.copyfile(value, path)
        for folder in ('cards', 'programs', 'overlays'):
            shutil.copytree(prepared.parent / folder, dest / folder)
        # Replace only the owned trees, preserving installed faceplate pacs and unrelated files.
        destination.mkdir(parents=True, exist_ok=True)
        for folder in ('calculators', 'faceplates', 'modules', 'cards', 'programs', 'overlays'):
            commit(destination / folder, dest / folder)
        (dest / 'models.json').replace(destination / 'models.json')
        dest.rmdir()
    except BaseException:
        abandon(dest)
        raise


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('prepared', type=Path)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--all-faces', action='store_true', help='also stage development bitmap faces')
    args = parser.parse_args()
    stage(args.prepared, args.destination, False if args.all_faces else None)
