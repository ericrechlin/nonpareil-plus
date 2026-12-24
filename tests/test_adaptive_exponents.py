#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise exponent entry and fixed-point LED rasterization on the Adaptive display families."""

from pathlib import Path
import subprocess
import sys

FACES = Path(__file__).resolve().parents[1] / 'pacs/adaptive/faces'
LED_MODELS = ('10', '19c', '91', '92', '95c', '97', '35', '45', '55', '70', '80', '65', '67',
              '21', '22', '25', '25c', '27', '29c', '31e', '32e', '33c', '33e', '34c', '37e', '38c', '38e')


def main():

    probe, roms = map(Path, sys.argv[1:])
    result = 0
    for model in LED_MODELS:
        face = FACES / f'{model}-adaptive' / f'{model}.kml'
        result |= subprocess.run([probe, face, roms / model / f'{model}.ncd', model], check=False).returncode
    for version in (1, 2, 3):
        face = FACES / f'35-adaptive/35-v{version}.kml'
        result |= subprocess.run([probe, face, roms / '35/35.ncd', '35'], check=False).returncode
    return result


if __name__ == '__main__':
    sys.exit(main())
