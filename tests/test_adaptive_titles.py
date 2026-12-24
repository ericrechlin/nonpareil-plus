#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Adaptive pac titles every face with its model's descriptive name.

    test_adaptive_titles.py

The title bar shows the KML title; the Windows host prefixes "HP-" to a title
that begins with a digit. The bundled Adaptive skins are titled with the
model's descriptive name (tools/test_menu_names.py), so every Adaptive face
takes the same name instead of the pac's: a window reads
"HP-35 Scientific Calculator - Nonpareil+". A variant keeps its label, the
name View → Variant shows it by. The manifest keeps the pac's title, which
File → Select skin shows.
"""

from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
PAC_TITLE = 'Adaptive'
# Each model's title is the title of its stock KML (nui/<family>/<folder>/<model>.kml), where the bundled
# Adaptive skins and models.json take it.
TITLES = {
    '01': '01 Calculator Watch',
    '10': '10 Printing Calculator (reconstructed)',
    '10c': '10C Programmable Scientific Calculator',
    '11c': '11C Programmable Scientific Calculator',
    '12c': '12C Programmable Financial Calculator',
    '15c': '15C Programmable Scientific Calculator',
    '16c': '16C Programmable Computer Scientist Calculator',
    '19c': '19C Programmable Scientific Printing Calculator',
    '21': '21 Scientific Calculator',
    '22': '22 Financial Calculator',
    '25': '25 Programmable Scientific Calculator',
    '25c': '25C Programmable Scientific Calculator',
    '27': '27 Scientific/Financial Calculator',
    '29c': '29C Programmable Scientific Calculator',
    '31e': '31E Scientific Calculator',
    '32e': '32E Scientific Calculator',
    '33c': '33C Programmable Scientific Calculator',
    '33e': '33E Programmable Scientific Calculator',
    '34c': '34C Programmable Scientific Calculator',
    '35': '35 Scientific Calculator',
    '37e': '37E Financial Calculator',
    '38c': '38C Programmable Financial Calculator',
    '38e': '38E Programmable Financial Calculator',
    '41c': '41C Programmable Scientific Calculator',
    '41cv': '41CV Programmable Scientific Calculator',
    '41cx': '41CX Programmable Scientific Calculator',
    '45': '45 Advanced Scientific Calculator',
    '55': '55 Programmable Scientific Calculator',
    '65': '65 Magnetic Card Programmable Scientific Calculator',
    '67': '67 Magnetic Card Programmable Scientific Calculator',
    '70': '70 Financial Calculator',
    '80': '80 Financial Calculator',
    '91': '91 Scientific Printing Calculator',
    '92': '92 Financial Printing Calculator',
    '95c': '95C Programmable Scientific Printing Calculator (reconstructed)',
    '97': '97 Magnetic Card Programmable Scientific Printing Calculator',
    '75c': '75C Portable Computer',
}
WOODSTOCKS = ('21', '22', '25', '25c', '27', '29c')
# The label of each KML that carries one, by (model, variant). A model's default face is variant ''.
CE_TITLES = {(model, "ce"): f"HP {model} CE" for model in ("15c", "16c")}
LABELS = {**CE_TITLES, **{(model, 'dmstyle'): 'DM Style' for model in ('10c', '11c', '12c', '15c', '16c', '41cx')},
          **{(model, 'blanknut'): 'Blanknut' for model in ('41c', '41cv', '41cx')},
          **{(model, 'old'): 'Early display' for model in WOODSTOCKS},
          **{(model, ''): 'Late display' for model in WOODSTOCKS},
          ('01', ''): 'Gold, black keys', ('01', 'gold'): 'Gold, bronze keys', ('01', 'silver'): 'Silver, bronze keys',
          ('01', 'silverblack'): 'Silver, black keys',
          ('35', ''): 'Version 4', ('35', 'v3'): 'Version 3', ('35', 'v2'): 'Version 2', ('35', 'v1'): 'Version 1',
          ('75c', 'large'): 'Large Screen', ('75c', 'large-collapsed'): 'Large Screen, collapsed'}


def field(text, key):
    found = re.search(r'^\s*' + key + r'\s+"([^"\n]*)"', text, re.M)
    return found.group(1) if found else None


def stock_title(model):
    """The title of the model's stock KML, the name the bundled faces share."""
    stock, = [*(ROOT / 'nui').glob(f'*/*/{model}.kml'), *(ROOT / 'nui').glob(f'*/{model}.kml')]
    return field(stock.read_text(encoding='utf-8'), 'title')


def main():
    failures = []
    pac = ROOT / 'pacs/adaptive/faces'
    manifest = ET.parse(pac / 'manifest.xml').getroot()
    # (skin folder, file name, text) of every KML
    kmls = [(kml.parent.name, kml.name, kml.read_text(encoding='utf-8'))
            for kml in sorted(pac.glob('*-adaptive/*.kml'))]
    if manifest.get('title') != PAC_TITLE:
        failures.append(f'manifest.xml: title {manifest.get("title")!r}, expected {PAC_TITLE!r} '
                        '(File → Select skin names the pac by it)')
    seen = set()
    for skin, name, text in kmls:
        model = skin[:-len('-adaptive')]
        seen.add(model)
        variant = name[:-len('.kml')][len(model):].removeprefix('-')
        title, label = field(text, 'title'), field(text, 'label')
        expected = CE_TITLES.get((model, variant), TITLES.get(model))
        if title != expected:
            failures.append(f'{skin}/{name}: title {title!r}, expected {expected!r}')
        if label != LABELS.get((model, variant)):
            failures.append(f'{skin}/{name}: label {label!r}, expected {LABELS.get((model, variant))!r}')
    for model in sorted(seen ^ set(TITLES)):
        failures.append(f'{model}: ' + ('in the pac, absent from TITLES' if model in seen else 'in TITLES, absent from the pac'))
    for model, title in sorted(TITLES.items()):
        if stock_title(model) != title:
            failures.append(f'{model}: stock KML title {stock_title(model)!r}, TITLES {title!r}')

    for failure in failures:
        print('FAIL', failure)
    if failures:
        return 1
    print(f'PASS {len(kmls)} Adaptive KMLs of {len(seen)} models carry their descriptive names; '
          f'{len(LABELS)} variant labels; the manifest is titled {PAC_TITLE}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
