#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""0.16: the packages ship only the adaptive faces, and old or
upstream Nonpareil skins load onto the running calculator instead. This loads
every skin of three primary sources, read-only from the upstream repository
(https://github.com/brouhaha/nonpareil, our "upstream" remote):

- release-0.78 (2006-10-31) kml/ with image/;
- release-0.79 (093b4cf0, 2008-08-24, "Release 0.79.") kml/ with image/; its
  kml/SConscript names the skins that release installed;
- upstream/main nui/ (the unreleased skins, shared images in parent folders).

Each skin is staged the way a user's ZIP or folder is loaded: its KML and the
images it names, found beside it, in a parent folder (nui/), or in the release's
image/ folder, all in one folder, with no ROM. Then np-skin-load opens the
model's packaged adaptive face and applies the skin (np_skin_preflight,
np_select_skin, the running calculator's ROM). Writes result.json, README.md
and a PNG of each loaded skin to --output.

    python3 tools/external_skins.py [--tool build/native-small/np-skin-load]
        [--calculators build/all-calculators] [--output DIR]
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_android_assets import kml_references  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
SOURCES = [
    ('0.78', 'release-0.78', ['kml', 'image'], 'kml'),
    ('0.79', 'release-0.79', ['kml', 'image'], 'kml'),
    ('upstream', 'upstream/main', ['nui'], 'nui'),
]


def git(*args):
    return subprocess.run(['git', *args], cwd=ROOT, check=True, capture_output=True, text=True).stdout


def released_079(tree):
    """The KMLs release 0.79 installed (kml/SConscript 'kmls')."""
    text = (tree / 'kml' / 'SConscript').read_text()
    block = re.search(r'kmls\s*=\s*Split\s*\(\s*"""(.*?)"""', text, re.S)
    return set(block.group(1).split()) if block else set()


def find_image(name, kml, tree):
    """An image a KML names: beside it, in a parent folder, or in image/."""
    for folder in [kml.parent, *kml.parent.parents]:
        if (folder / name).is_file():
            return folder / name
        if folder == tree:
            break
    for candidate in (tree / 'image' / name, tree / 'image' / Path(name).name):
        if candidate.is_file():
            return candidate
    return None


def voyager_image(name, kml, tree, scratch):
    """The release builds each Voyager's image (11c.png...) from its base and
    voyager_segments.png (image/SConscript: pnmcat -lr base segments | pnmtopng),
    so the release ships only the pieces. This does the same join: the base on
    the left, the segment chart on the right, the shorter centred (pnmcat's
    default) on black."""
    base = find_image(Path(name).stem + '_base.png', kml, tree)
    segments = find_image('voyager_segments.png', kml, tree)
    if not (name.endswith('.png') and base and segments):
        return None
    left, right = Image.open(base).convert('RGB'), Image.open(segments).convert('RGB')
    joined = Image.new('RGB', (left.width + right.width, max(left.height, right.height)), (0, 0, 0))
    joined.paste(left, (0, (joined.height - left.height) // 2))
    joined.paste(right, (left.width, (joined.height - right.height) // 2))
    out = scratch / 'voyager' / tree.name / name
    out.parent.mkdir(parents=True, exist_ok=True)
    joined.save(out)
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--tool', type=Path, default=ROOT / 'build/native-small/np-skin-load')
    p.add_argument('--calculators', type=Path, default=ROOT / 'build/all-calculators')
    p.add_argument('--output', type=Path, default=ROOT / 'build/external-skins')
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    results = []
    with tempfile.TemporaryDirectory() as scratch:
        scratch = Path(scratch)
        for label, ref, paths, top in SOURCES:
            commit = git('rev-parse', ref + '^{commit}').strip()
            tree = scratch / label
            tree.mkdir()
            archive = subprocess.run(['git', 'archive', ref, *paths], cwd=ROOT, check=True, capture_output=True).stdout
            subprocess.run(['tar', '-x', '-C', str(tree)], input=archive, check=True)
            released = released_079(tree) if label == '0.79' else None
            for kml in sorted((tree / top).rglob('*.kml')):
                relative = kml.relative_to(tree).as_posix()
                blob = git('rev-parse', f'{ref}:{relative}').strip()
                text = kml.read_text(encoding='latin-1')
                model = re.search(r'^\s*model\s+"([^"]+)"', text, re.M)
                model = model.group(1) if model else None
                entry = {'source': label, 'ref': ref, 'commit': commit, 'kml': relative, 'blob': blob, 'model': model}
                if released is not None:
                    entry['released'] = kml.name in released
                stage = scratch / 'stage' / label / relative.replace('/', '_')[:-4]
                stage.mkdir(parents=True)
                shutil.copy(kml, stage / kml.name)
                missing = []
                for name in sorted(kml_references(text)):
                    found = find_image(name, kml, tree)
                    if found is None:
                        found = voyager_image(name, kml, tree, scratch)
                    if found is None:
                        missing.append(name)
                        continue
                    (stage / name).parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy(found, stage / name)
                entry['missing_images'] = missing
                base = a.calculators / f'{model}-adaptive' / f'{model}.kml'
                if not model or not base.is_file():
                    entry['result'] = f'fail model: no packaged adaptive face for model {model!r}'
                else:
                    ppm = stage / 'render.ppm'
                    run = subprocess.run([str(a.tool), str(base), str(stage / kml.name), str(ppm)],
                                         capture_output=True, text=True, timeout=120)
                    entry['result'] = (run.stdout.strip() or run.stderr.strip() or f'exit {run.returncode}')
                    if entry['result'].startswith('ok') and ppm.is_file():
                        png = f"{label}-{relative.replace('/', '_')[:-4]}.png"
                        image = Image.open(ppm)
                        image.thumbnail((360, 360))
                        image.save(a.output / png)
                        entry['png'] = png
                # An unreleased 0.79 KML whose images never existed in the
                # release is reported, not counted as a failure.
                entry['status'] = ('loaded' if entry['result'].startswith('ok') else
                                   'unreleased-no-image' if released is not None and not entry['released']
                                   and missing else 'failed')
                print(f"{label:9} {relative:34} {str(model):7} {entry['result']}", flush=True)
                results.append(entry)
    count = lambda status: sum(r['status'] == status for r in results)
    ok, unreleased, failed = count('loaded'), count('unreleased-no-image'), count('failed')
    (a.output / 'result.json').write_text(json.dumps(
        {'loaded': ok, 'unreleased_no_image': unreleased, 'failed': failed, 'total': len(results), 'skins': results},
        indent=1) + '\n')
    lines = ['# External skins loaded onto the adaptive faces (0.16)', '',
             f'{ok} of {len(results)} skins load; {unreleased} unreleased 0.79 KMLs name images that never existed '
             f'(reported, not failed); {failed} failed.', '', '| source | KML | model | status | result |', '|---|---|---|---|---|']
    for r in results:
        lines.append(f"| {r['source']} | {r['kml']} | {r['model']} | {r['status']} | "
                     f"{r['result']}{' (missing: ' + ', '.join(r['missing_images']) + ')' if r['missing_images'] else ''} |")
    (a.output / 'README.md').write_text('\n'.join(lines) + '\n')
    print(f'{ok}/{len(results)} skins load, {unreleased} unreleased without images, {failed} failed')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
