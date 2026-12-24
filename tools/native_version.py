#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The release version and the release asset names, from VERSION — the one
file a release's version commit changes.

Release asset names carry the version number, as emu-web's already do
(emu-web-0.8.zip, emu-web-0.8-source.zip): nonpareil-plus-<version>-win64.zip,
nonpareil-plus-<version>.apk, nonpareil-plus-<version>-web.zip and
nonpareil-plus-<version>-source.zip. <version> is VERSION's leading number
(0.23-preview -> 0.23), the same leading numbers that give Windows' a.b.c.d.

    from native_version import asset_names, release_version, version_pair
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PREFIX = 'nonpareil-plus-'


def version_pair(source=ROOT):
    """(name, code) exactly as VERSION declares them."""
    values = {}
    for line in (Path(source) / 'VERSION').read_text().splitlines():
        match = re.match(r'^([a-z]+)=(.*)$', line)
        if match:
            values[match.group(1)] = match.group(2).strip()
    missing = {'name', 'code'} - values.keys()
    if missing:
        raise ValueError('VERSION does not define ' + ', '.join(sorted(missing)))
    return values['name'], values['code']


def release_version(source=ROOT):
    """The asset-name version: VERSION's leading number, without -preview."""
    name, _code = version_pair(source)
    match = re.match(r'^(\d+(?:\.\d+)+)', name)
    if not match:
        raise ValueError(f'VERSION name has no leading version number: {name}')
    return match.group(1)


def asset_names(source=ROOT):
    """The release asset names this VERSION stages, {kind: filename}."""
    prefix = f'{PREFIX}{release_version(source)}-'
    return {'win64': prefix + 'win64.zip',
            'apk': prefix.removesuffix('-') + '.apk',
            'web': prefix + 'web.zip',
            'source': prefix + 'source.zip'}
