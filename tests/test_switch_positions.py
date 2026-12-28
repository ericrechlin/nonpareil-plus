#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every switch position that a Nonpareil 0.78 skin places on its picture can be clicked.
test_switch_positions.py PROGRAM CALCULATORS [FACES]: small skins with the switches of the nine faces
of 0.78 that have them; with FACES, a folder of unpacked faces (21-classic/21.kml ...), those too."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image

# model: (size, places of the positions) of each switch
SWITCHES = {
    '21': [((15, 10), [(56, 76), (71, 76)]), ((15, 10), [(151, 76), (166, 76)])],
    '25': [((18, 13), [(66, 90), (84, 90)]), ((18, 13), [(178, 90), (196, 90)])],
    '32e': [((15, 14), [(69, 142), (84, 142)])],
    '33c': [((15, 10), [(68, 139), (83, 139)]), ((15, 10), [(160, 139), (175, 139)])],
    '34c': [((15, 10), [(70, 142), (85, 142)]), ((15, 10), [(167, 142), (182, 142)])],
    '37e': [((15, 12), [(66, 137), (81, 137)]), ((15, 12), [(160, 137), (175, 137)])],
    '38c': [((15, 10), [(70, 145), (85, 145)]), ((15, 10), [(169, 145), (184, 145)])],
    '38e': [((15, 10), [(70, 145), (85, 145)]), ((15, 10), [(169, 145), (184, 145)])],
    '55': [((20, 12), [(80, 125), (100, 125)]), ((17, 12), [(191, 127), (208, 127), (225, 127)])],
}


def skin(folder, model):
    Image.new('RGB', (300, 520), (90, 90, 90)).save(folder / 'face.png')
    lines = [f'global title "{model}" hardware "Spice" model "{model}" image "face.png" end',
             'display offset 10 10 size 200 40 digits 12 size 15 12 offset 5 5 end',
             "character '0' segment 'a' end segment 'a' line offset 0 0 size 6 1 end end"]
    for number, ((width, height), places) in enumerate(SWITCHES[model]):
        lines += [f'switch {number} size {width} {height} default {len(places) - 1}',
                  *(f'position {p} offset {x} {y} end' for p, (x, y) in enumerate(places)), 'end']
    path = folder / f'{model}.kml'
    path.write_text('\n'.join([*lines, '']))
    return path


def main():
    program, calculators, *faces = sys.argv[1:]
    failed = []
    with tempfile.TemporaryDirectory() as tmp:
        for model, switches in SWITCHES.items():
            kml = [skin(Path(tmp), model)] + [Path(folder, f'{model}-classic', f'{model}.kml') for folder in faces]
            wanted = f'positions {sum(len(places) for _, places in switches)} failures 0'
            for path in kml:
                run = subprocess.run([program, Path(calculators, model, f'{model}.kml'), path],
                                     capture_output=True, text=True)
                print(model, path.parent.name if faces else '', run.stdout.strip().splitlines()[-1:] or run.stderr.strip())
                if run.returncode or wanted not in run.stdout:
                    print(run.stdout, run.stderr)
                    failed.append(f'{model} {path}')
    if failed:
        sys.exit(f'FAIL {len(failed)} of the skins: ' + ', '.join(failed))
    print('PASS every switch position')


if __name__ == '__main__':
    main()
