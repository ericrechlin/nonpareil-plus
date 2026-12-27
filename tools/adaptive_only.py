# SPDX-License-Identifier: GPL-2.0-or-later
"""0.16: the packages (Web ZIP, Windows ZIP, Android APK) ship only
the adaptive faces. "No, don't ship the bitmap skins. They will be obsolete
and just take up space." The bitmap skins stay in the source tree and the
development calculators tree as test fixtures; an old Nonpareil skin loads at
run time instead (Load skin… on the web and Android, File > Open on Windows).

shipped(relative): whether a file of the prepared calculators tree (a path
relative to it, as verify_android_assets.validate_assets lists them) goes into
a package: the <model>-adaptive folders (each
with the model's own NCD), models.json (rewritten, below) and the modules.

shipped_models(document): the packaged models.json: every model without its
bitmap variants and with "stock": false (no <model>/ folder), its adaptive
faces and default_skin unchanged.
"""
import copy
import json
import shutil
from pathlib import Path, PurePosixPath

# Step 3 of the move to adaptive faces only: on since every frontend lists and opens
# models by their adaptive folder (step 1) and a missing stock folder can no
# longer silently unregister tests (step 2). The packages carry no bitmap skin.
SHIP_ADAPTIVE_ONLY = True


def variant_folders(document):
    """The appearance-variant folders: faces of the same
    model, listed in models.json appearance_variants, shipped with the
    adaptive faces unlike the bitmap skins."""
    return frozenset(f"{m.get('id')}-{v.get('variant')}"
                     for m in document.get('models', [])
                     for v in m.get('appearance_variants') or [] if isinstance(v, dict))


def adaptive_folder(name):
    return name.endswith('-adaptive')


def shipped(relative, variants=frozenset()):
    parts = PurePosixPath(str(relative).replace('\\', '/')).parts
    if not parts:
        return False
    if len(parts) == 1:
        return parts[0] == 'models.json'
    return parts[0] in variants or adaptive_folder(parts[0]) or parts[0] == 'modules'


def shipped_models(document):
    out = copy.deepcopy(document)
    for model in out.get('models', []):
        if not model.get('adaptive'):
            raise ValueError(f"{model.get('id')}: no adaptive face, so nothing of it would ship")
        model['variants'] = []
        model['stock'] = False
        model['default_skin'] = model['adaptive']['variant']
    return out


def check_shipped(names, prefix='faceplates/', variants=frozenset()):
    """Problems if a package (its member names) carries a bitmap skin folder."""
    problems = []
    for name in names:
        if name.endswith("/") or not name.startswith(prefix):
            continue
        relative = name[len(prefix):]
        if '/' in relative and not shipped(relative, variants):
            problems.append(f'{name}: a bitmap skin file in the package')
    return problems




def shipped_json(document):
    """The full adaptive catalog, before runtime layout and platform packaging."""
    return (json.dumps(shipped_models(document), indent=2) + '\n').encode()


def ship(required, calculators, only=None):
    """{relative path: source Path, or bytes for the rewritten models.json} of
    the prepared calculators tree that a package carries: every required file,
    or with SHIP_ADAPTIVE_ONLY the adaptive faces only."""
    only = SHIP_ADAPTIVE_ONLY if only is None else only
    calculators = Path(calculators)
    if not only:
        return {r: calculators / r for r in required}
    variants = variant_folders(json.loads((calculators / 'models.json').read_text()))
    files = {r: calculators / r for r in required if shipped(r, variants) and r.as_posix() != 'models.json'}
    files[Path('models.json')] = shipped_json(json.loads((calculators / 'models.json').read_text()))
    return files


def prune_tree(root):
    """Make a prepared calculators tree adaptive-only in place (the Android
    assets copy, which the APK packs whole): remove every bitmap skin folder
    and rewrite models.json; a model's roms/ (the HP-75C's, tools/runtime_layout.py)
    stays. Returns the folders removed."""
    root = Path(root)
    document = json.loads((root / 'models.json').read_text())
    data = shipped_json(document)
    variants = variant_folders(document)
    removed = []
    for path in sorted(root.iterdir()):
        if path.is_dir() and path.name not in variants and not adaptive_folder(path.name) and path.name != 'modules':
            if (path / 'roms').is_dir():
                for item in path.iterdir():
                    if item.name != 'roms':
                        shutil.rmtree(item) if item.is_dir() else item.unlink()
            else:
                shutil.rmtree(path)
            removed.append(path.name)
    (root / 'models.json').write_bytes(data)
    return removed
