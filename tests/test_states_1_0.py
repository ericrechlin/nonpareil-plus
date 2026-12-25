#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What the released version 1.0 saved opens in this one: a state of every model, written by
the web page of 1.0 (tests/fixtures/states-1.0.zip). It must open without a notice, show what
1.0 showed, and hold the same registers and memory."""
import json
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path


# The clocks that go on while a state is closed: opening it sets them by the computer's.
CLOCK = {'01': {'last_second', 'last_hour', 'sw_saved_at_us'}, '75c': {'timer', 'timer_low'}}


def contents(path, clock):
    """Every value in a state, in order, by its place. The first element's own attributes are left out,
    and the folder of a module's file."""
    values = []

    def walk(node, place):
        for child in node:
            here = place + '/' + child.tag + ':' + (child.get('name') or child.get('addr') or '')
            attributes = dict(child.attrib)
            if child.tag == 'module' and 'path' in attributes:
                attributes['path'] = attributes['path'].rpartition('/')[2]
            if child.get('name') not in clock:
                values.append((here, tuple(sorted(attributes.items())), (child.text or '').strip()))
            walk(child, here)
    walk(ET.parse(path).getroot(), '')
    return values


def main():
    program, calculators, fixture = sys.argv[1:4]
    failed = 0
    with tempfile.TemporaryDirectory(prefix='np-states-') as temp:
        with zipfile.ZipFile(fixture) as archive:
            archive.extractall(temp)
        models = json.loads(Path(temp, 'index.json').read_text(encoding='utf-8'))
        for model, shown in models.items():
            old, new = Path(temp, model + '.nst'), Path(temp, model + '.again.nst')
            places = [Path(calculators, folder, model + '.kml') for folder in (model, model + '-adaptive')]
            skin = next((place for place in places if place.is_file()), places[0])
            result = subprocess.run([program, str(skin), str(old), str(new)],
                                    capture_output=True, text=True, encoding='utf-8')
            notice, _, display = result.stdout.partition('\n')
            faults = []
            if result.returncode:
                faults.append('does not open: ' + (notice or result.stderr.strip()))
            else:
                if notice:
                    faults.append('notice: ' + notice)
                if display.strip() != shown:
                    faults.append(f'shows {display.strip()!r}, 1.0 showed {shown!r}')
                clock = CLOCK.get(model, ())
                before, after = contents(old, clock), contents(new, clock)
                changed = [f'{a} is now {b}' for a, b in zip(before, after) if a != b]
                if changed or len(before) != len(after):
                    faults.append(f'{len(changed)} values differ, {len(before)} and {len(after)} in all: ' + '; '.join(changed[:3]))
            for fault in faults:
                print(f'HP-{model}: {fault}')
            failed += bool(faults)
    print(f'{len(models)} states of version 1.0, {failed} failed')
    return 1 if failed or not models else 0


if __name__ == '__main__':
    raise SystemExit(main())
