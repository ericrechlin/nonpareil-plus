#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the print on every prepared library card in the production renderer."""

from pathlib import Path
import subprocess
import sys


def main():
    hp65 = sys.argv[1] == '--hp65'
    probe, prepared = map(Path, sys.argv[2:] if hp65 else sys.argv[1:])
    manifests = sorted((prepared / 'cards').glob('cards-*/manifest.xml'))
    calculators = prepared / 'all-calculators'
    if not manifests:
        return 77

    if hp65:
        result = 0
        for model, adaptive, bitmap in (
            ('67', (0, 1, 2, 3, 6, 8), (('67', 0), ('67-landscape', 2))),
            ('97', (4, 5, 10), (('97', 4), ('97-portrait', 0))),
        ):
            rom = calculators / model / f'{model}.ncd'
            views = [(f'{model}-adaptive', view) for view in adaptive] + list(bitmap)
            for group, view in views:
                skin = calculators / group / f'{model}.kml'
                status = subprocess.run([probe, '--hp65', str(view), skin, rom, *manifests],
                                        check=False).returncode
                if status == 77:
                    print(f'{group} has no Compact mode', flush=True)
                else:
                    result |= status
        return result

    # The prepared default faces are checked against the generated ones by default-faces.
    result = 0
    for model, views in (('65', range(4)), ('67', range(4)), ('97', (4, 5))):
        skin = calculators / f'{model}-adaptive' / f'{model}.kml'
        rom = calculators / model / f'{model}.ncd'
        for view in views:
            result |= subprocess.run([probe, str(view), skin, rom, *manifests], check=False).returncode
    return result


if __name__ == '__main__':
    sys.exit(main())
