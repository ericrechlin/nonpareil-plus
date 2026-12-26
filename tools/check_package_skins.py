#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every skin a release offers must resolve to files inside that release.

The frontends build their skin menus from models.json: each model's
stock skin (<id>/), its orientation variant (<id>-<variant>/) and, where listed,
its adaptive face (<id>-adaptive/). A packaged Web or Windows ZIP that carries a
menu entry without its files fails at runtime (preview 0.15 candidate: the Web
menu offered "HP-15C Adaptive" while the face was not in the ZIP).

For every offered skin this checks, inside the archive (or a packager's dry-run
payload): the KML, the model's NCD, every image/bitmap the KML names, an
adaptive KML's face and the fonts that face names, and every file the manifest
lists for that skin.

    check_package_skins.py --zip dist/nonpareil-plus-<version>-web.zip [--zip ...]
    check_package_skins.py --calculators build/all-calculators
        (dry-runs the Web and Windows packagers' payloads on prepared assets,
         with placeholder runtime files; nothing is written)
Exit 0 when every offered skin resolves, 1 otherwise.
"""
import argparse
import json
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_android_assets import ROOT, skin_files  # noqa: E402

PREFIX = 'faceplates/'


def offered_skins(document):
    """(model id, menu label, folder, manifest file list or None) for every skin."""
    for model in document.get('models', []):
        name = model.get('id')
        # 0.16: "stock": false is an adaptive-only model.
        if model.get('stock', True):
            yield name, 'stock', name, None
        for variant in model.get('variants') or []:
            yield name, variant.get('variant'), f"{name}-{variant.get('variant')}", variant.get('files') or []
        # Appearance variants ship like any other skin.
        for entry in model.get('appearance_variants') or []:
            yield name, entry.get('display_label') or entry.get('variant'), \
                f"{name}-{entry.get('variant')}", entry.get('files') or []
        adaptive = model.get('adaptive')
        if adaptive is not None:
            yield name, adaptive.get('display_label') or 'adaptive', f'{name}-adaptive', adaptive.get('files') or []


def check(names, read):
    """Problems (list of str) and the number of skins checked, for an archive
    with member names `names` whose bytes read(name) returns."""
    names = set(names)
    if 'models.json' not in names:
        return ['models.json is missing'], 0
    document = json.loads(read('models.json'))
    problems, count = [], 0
    # Every skin folder in the archive is one models.json offers: a package
    # without its bitmap skins must not carry them unlisted, and a
    # listed skin must not go missing.
    offered = {folder for _, _, folder, _ in offered_skins(document)}
    for name in sorted(names):
        if name.startswith(PREFIX) and name.count('/') >= 2:
            folder = name[len(PREFIX):].split('/', 1)[0]
            if folder not in offered:
                problems.append(f'{name}: in a skin folder models.json does not offer')
                offered.add(folder)   # one report per folder
    if not any(m.get('adaptive') for m in document.get('models', [])):
        problems.append('no model offers an adaptive face')
    for model, label, folder, listed in offered_skins(document):
        count += 1
        base = f'{PREFIX}{folder}/'
        kml = base + model + '.kml'
        if kml not in names:
            problems.append(f'{model} skin {label!r}: {kml} is missing')
            continue

        def text(entry):
            return read(base + entry).decode('utf-8', 'replace') if base + entry in names else None
        needed = skin_files(read(kml).decode('utf-8', 'replace'), text) | set(listed or [])
        for path in sorted({base + name for name in needed if not name.endswith('.ncd')} |
                           {f'calculators/{model}/{model}.ncd'}):
            if path not in names:
                problems.append(f'{model} skin {label!r}: {path} is missing')
    # The ROMs a model loads beside its NCD (the HP-75C's, models.json "roms") ship with it.
    roms = {f'calculators/{m["id"]}/roms/{rom}' for m in document.get('models', [])
            for rom in m.get('roms', [])}
    for path in sorted(roms - names):
        problems.append(f'{path}: listed in models.json but missing')
    for name in sorted(names):
        if name in roms:
            continue
        if name.startswith('calculators/') and not name.endswith('.ncd') or name.startswith(PREFIX) and name.endswith('.ncd'):
            problems.append(f'{name}: misplaced calculator or faceplate asset')
    return problems, count


def check_zip(path):
    with zipfile.ZipFile(path) as archive:
        from web_assets import original
        names = [i.filename for i in archive.infolist() if not i.is_dir()]
        if any(original(n) == 'assets.txt' for n in names):
            actual = {original(n): n for n in names}
            return check(actual, lambda n: archive.read(actual[n]))
        return check(names, archive.read)


def check_payload(files):
    """files: {archive name: source path} as returned by the packagers' dry runs."""
    return check(files.keys(), lambda name: files[name] if isinstance(files[name], bytes)
                 else Path(files[name]).read_bytes())


def dry_run(calculators, source=ROOT):
    """The Web and Windows payloads for prepared assets, with placeholder
    runtime files (the WASM build and nonpareil.exe are not needed to list them)."""
    from package_native import win64_payload
    from package_web import RUNTIME, payload
    from release_notices import WEB_SDK
    with tempfile.TemporaryDirectory(prefix='np-skin-check-') as temp:
        build = Path(temp)
        for name in (*RUNTIME, 'nonpareil.exe', *WEB_SDK.values()):
            (build / name).parent.mkdir(parents=True, exist_ok=True)
            (build / name).write_bytes(b'placeholder')
        return {'web': payload(build, calculators, source), 'win64': win64_payload(build, calculators, source)}


def report(label, problems, count):
    for problem in problems:
        print(f'FAIL {label}: {problem}')
    print(f'{label}: {count} offered skins, {len(problems)} unresolved files')
    return not problems and count > 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--zip', type=Path, action='append', default=[])
    parser.add_argument('--calculators', type=Path)
    args = parser.parse_args()
    if not args.zip and not args.calculators:
        parser.error('give --zip and/or --calculators')
    ok = True
    for path in args.zip:
        ok &= report(path.name, *check_zip(path))
    if args.calculators:
        try:
            payloads = dry_run(args.calculators)
        except ValueError as ex:
            print(f'FAIL packager dry run: {ex}')
            return 1
        for label, files in payloads.items():
            ok &= report(f'{label} payload', *check_payload(files))
            if 'programs/library.xml' not in files:
                print(f'FAIL {label} payload: no Program Library (programs/library.xml)')
                ok = False
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
