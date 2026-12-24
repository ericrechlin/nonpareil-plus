#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pack Nonpareil-Lite's card libraries: every card of the HP-65, 67 and 97, with its drawing if it has one."""
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "lite"), str(ROOT / "tools")]
from card_pac_assets import runtime_files  # noqa: E402
from card_pack import card_collections, pack_cards  # noqa: E402

files, inventory = runtime_files()
for model in ("65", "67", "97"):
    archive, _ = pack_cards(model, files, inventory)
    size, = struct.unpack_from("<I", archive)
    catalog = json.loads(archive[4:4 + size])[1]
    cards = drawn = used = 0
    for collection, (name, _, rows, _) in zip(card_collections(model, inventory), catalog, strict=True):
        assert name == collection["id"] and len(rows) == len(collection["cards"]), name
        for _, _, filename, _, _, media, art, *_ in rows:
            assert media and bool(art) == (Path(name, filename + ".vector") in files), (name, filename)
            cards, drawn, used = cards + 1, drawn + bool(art), used + media + art
    assert cards and 4 + size + used == len(archive), model
    print(f"PASS HP-{model}: {cards} cards packed, {drawn} with a drawing")
