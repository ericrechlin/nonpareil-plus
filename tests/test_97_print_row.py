#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measure the below-key caption rows on the HP-97 and HP-92."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def check_row(model, *legends):
    face = ROOT / f'pacs/adaptive/faces/{model}-adaptive/{model}.face'
    texts = [line.split() for line in face.read_text(encoding='utf-8').splitlines()
             if line.startswith('text ')]
    row = []
    for legend in legends:
        align = 'right' if legend.endswith(':') else 'center'
        matches = [text for text in texts if text[4:6] == ['gold', align] and text[-1] == f'"{legend}"']
        assert len(matches) == 1, (model, legend, matches)
        row.append(matches[0])
    assert all(text[2] == row[0][2] and text[4] == 'gold' and text[6] == 'bold' for text in row if text[-1] != '"\ue106"'), (model, row)
    print(f'PASS HP-{model}: {", ".join(legends)} share the line at {row[0][2]}')


if __name__ == '__main__':
    check_row('97', 'PRINT:', 'SPACE', 'PRGM', 'REG', 'STACK')
    check_row('92', 'LIST:', 'STACK', 'REG', '\ue106', 'FINANCE')
