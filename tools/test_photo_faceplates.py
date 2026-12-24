#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Boot each packaged Photo skin and verify its pointer-to-simulator input."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET
import zipfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path, help='np-photo-faceplate-test executable')
    parser.add_argument('runtime', type=Path, help='prepared split runtime')
    parser.add_argument('photo', type=Path, help='Photo faceplate ZIP')
    parser.add_argument('classic', type=Path, nargs='?', help='Classic Nonpareil faceplate ZIP')
    parser.add_argument('screens', type=Path, help='destination for rendered comparisons')
    parser.add_argument('--adaptive', action='store_true', help='compare every face to bundled Adaptive')
    args = parser.parse_args()
    if not args.adaptive and args.classic is None:
        parser.error('provide a Classic faceplate ZIP or use --adaptive')
    args.screens.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        for path in (args.photo,) if args.adaptive else (args.photo, args.classic):
            with zipfile.ZipFile(path) as archive:
                archive.extractall(root)
        runtime = args.runtime.resolve()
        (root / 'calculators').symlink_to(runtime / 'calculators', target_is_directory=True)
        photo = root / 'faceplate-pacs/photo'
        classic = root / 'faceplate-pacs/classic'
        models = [face.get('model') for face in ET.parse(photo / 'manifest.xml').getroot()]
        if len(set(models)) != 37 or len(models) != 37:
            raise ValueError('Expected one face for each of the 37 photographed models')
        failed = []
        for model in models:
            adaptive = runtime / f'faceplates/{model}-adaptive/{model}.kml'
            comparison = classic / f'{model}-classic/{model}.kml'
            variant = 'classic'
            if args.adaptive or not comparison.is_file():
                variant = 'adaptive'
                comparison = adaptive
                print(f'HP-{model.upper()}: using the bundled Adaptive comparison', flush=True)
            paths = [photo / f'{model}-photo/{model}.kml', adaptive, comparison,
                     args.screens / f'{model}-photo.png', args.screens / f'{model}-{variant}.png']
            if subprocess.run([args.probe.resolve(), *paths], check=False).returncode:
                failed.append(model)
        if failed:
            parser.exit(1, 'Failed models: ' + ', '.join(failed) + '\n')


if __name__ == '__main__':
    main()
