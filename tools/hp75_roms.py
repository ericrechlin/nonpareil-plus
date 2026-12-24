#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the HP-75C ROM images in roms/hp75/ against their pinned SHA-256.

The images and their sources are listed in roms/hp75/README.md.
tools/prepare_models.py checks them with this before it copies them into a
build, and CTest hp75-roms runs it.

    python3 tools/hp75_roms.py      # check roms/hp75/
"""
import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEST = ROOT / 'roms' / 'hp75'

# Where they come from, for reference.
SOURCE = 'https://www.jeffcalc.hp41.eu/emu75/files/rom75.zip'
ZIP_SIZE = 88833
ZIP_SHA256 = 'b9396f3d2aead5820dc91f39d30302217978812e979ace35e11f123761e26285'

# file: (size, SHA-256)
FILES = {
    'SYSROM_D.BIN': (32768, '0bfbab0bd428f547e64c9b193181cde7101bad7fef0a6bdfe0ba1ca7c4f1a16e'),
    'ALTROM1D.BIN': (8192, '34b7546c276afd00b53bb78af7448dc4bc1cd96eaf34d1c13b4b6c37a5fe947c'),
    'MELROM_D.BIN': (8192, 'efba6dd1a523c43564569c6664e7e8bfb300195ec140518c5cf76dc50a1015c4'),
    'BASROM_D.BIN': (8192, 'b11636b9aca5f6b562c1f93a1131edc2f8f8e09538f184712cf227116d4cde1a'),
    'IOROM.BIN': (24576, '7779ab7bfaebee0b991e736d4c3d7e6da76ab384134f3b3e04247ee6d2ba617c'),
    'MATH.BIN': (16384, '41775ff4b2ae13a46e2903b0cfbde1cba1bb9611fd70c60fd7b4d86df94f8eab'),
    'EXPPOD.BIN': (16384, '7e71431ac7fb43275b316c8ed04b90ebd0e73afd87bad84f6aef7318b530d312'),
    'VISICALC.BIN': (32768, '0297a90ae29f85aefde9492dea704a2f7837ba3a23c84d139ddc019ef596e76d'),
    'FORMAT75.BIN': (8192, '072f246770f34382bdcff02d2eb330b045f81ec88233d57f6a409337c05c3da8'),
    'SURVEY.BIN': (16384, '00ecc753f591b73143715e9523dd1b809c26cd007c88f79f59c235ec53b57079'),
    'PLOTTER.BIN': (8192, '5557708173db2453c23acd7c7f33c062b19e5654388f66f2abbee0e5125e3048'),
    'DIAG75.BIN': (8192, 'c2980a2fd19e101917b1fcd66291cbcce2b1a3d9aace7b0a8c74512adcc5d564'),
}


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def check(dest: Path = DEST, quiet: bool = False, names=None) -> int:
    """The number of ROMs (names, or all of them) missing from dest or not
    matching their pinned size and SHA-256."""
    bad = 0
    for name in names or FILES:
        size, digest = FILES[name]
        p = dest / name
        if not p.is_file():
            msg = f'{name} missing'
            bad += 1
        else:
            data = p.read_bytes()
            if len(data) != size or sha256(data) != digest:
                msg = f'{name} does not match'
                bad += 1
            else:
                msg = f'{name} OK'
        if not quiet:
            print(msg)
    return bad


if __name__ == '__main__':
    sys.exit(1 if check() else 0)
