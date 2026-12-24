#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every historic HP nameplate uses the attached emblem's cubic paths."""
from pathlib import Path

root = Path(__file__).resolve().parents[1] / 'nui'
families = ('classic', 'kiss', 'nut', 'spice', 'sting', 'topcat', 'voyager', 'woodstock')
problems = []
for family in families:
    for face in sorted((root / family).rglob('*.face')):
        lines = face.read_text(encoding='utf-8').splitlines()
        paths = [line for line in lines if line.startswith('path ')]
        if family in ('nut', 'voyager'):
            inks = {'brand'} if family == 'nut' and not face.stem.endswith('landscape') else {'emblem_panel'}
            expected = inks
        else:
            expected = {'logo_black'} if family == 'spice' else {'logo_black', 'logo_blue'}
        if any('\ue000' in line and line.startswith('text ') for line in lines):
            problems.append(f'{face.relative_to(root)}: contains the old roundel glyph')
        for ink in expected:
            if not any(line.split()[1] == ink and ' C ' in line for line in paths):
                problems.append(f'{face.relative_to(root)}: missing cubic emblem path in {ink}')
if problems:
    raise SystemExit('\n'.join(problems))
