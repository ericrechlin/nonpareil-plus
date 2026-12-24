# SPDX-License-Identifier: GPL-2.0-or-later
"""Build Lite's per-model library from the shared runtime card catalog."""
import json
import re
import struct
from pathlib import Path
import xml.etree.ElementTree as ET

from card_pac_assets import LICENSE_FILES, runtime_files
from ul_cards import programs, shown_sides, shown_title


def card_collections(model, inventory):
    prefixes = ("cards-hp65-",) if model == "65" else ("cards-hp67-97-", f"cards-hp{model}-")
    return [entry for entry in inventory["collections"]
            if entry["id"].startswith(prefixes) and entry["id"] != "cards-hp67-97-standard"]


def varint(value):
    result = bytearray()
    while value >= 128:
        result.append(128 | (value & 127))
        value >>= 7
    result.append(value)
    return result


def pack_art(data):
    """Encode traced paths with exact integer deltas. Keep lettering and geometry directives."""
    result = bytearray()
    for line in data.splitlines():
        if not line.startswith(b"graphic:"):
            result += line + b"\n"
            continue
        header, path = line.split(b" M ", 1)
        result += header + b"\0"
        current = [0, 0]
        axis = 0
        for token in [b"M", *path.split(b" #", 1)[0].split()]:
            if token in (b"M", b"L", b"Z"):
                result.append({b"M": 1, b"L": 2, b"Z": 3}[token])
                if axis:
                    raise ValueError("Unpaired coordinate in card artwork")
                continue
            value = int(token)
            delta = value - current[axis]
            current[axis] = value
            axis ^= 1
            result += varint((2 * delta if delta >= 0 else -2 * delta - 1) + 4)
        result.append(0)
    return result


def pack_prog(data, keys):
    lines = [line.strip() for line in data.decode("utf-8-sig", errors="surrogateescape").splitlines()]
    lines = [line for line in lines if line]
    protected = lines[0] == "PROTECT"
    if protected:
        lines.pop(0)
    head = lines.pop(0).split()
    if len(head) != 2 or head[0] != "PROG" or not 0 <= int(head[1]) <= 100:
        raise ValueError("Invalid HP-65 program header")
    count = int(head[1])
    if len(lines) < count:
        raise ValueError("Truncated HP-65 card")
    codes = bytearray([int(protected), count])
    for line in lines[:count]:
        code = " ".join(re.sub(r"^\d+:\s*", "", line).split())
        if not re.fullmatch(r"-?\d+(?: -?\d+)?", code):
            raise ValueError(f"Invalid HP-65 card code {code!r}")
        index = keys.setdefault(code, len(keys))
        codes.append(index)
    label = re.search(rb"(?m)^CARD NP-LABEL\r?\n", data)
    return codes + (data[label.start():] if label else b"")


def pack_magcard(data):
    root = ET.fromstring(data)
    if root.tag != "magcard" or any(root.get(key) != value for key, value in
                                   (("version", "1.0"), ("word-size", "28"), ("word-count", "34"))):
        raise ValueError("Unsupported magcard format")
    words = root.findall("word")
    slot = root.findall("card-slot")
    if len(words) != 34 or len(slot) > 1 or len(root) != len(words) + len(slot):
        raise ValueError("Invalid magcard words or metadata")
    result = bytearray([int(root.get("write-protect") == "1")])
    for first, second in zip(words[::2], words[1::2]):
        a, b = int(first.text, 16), int(second.text, 16)
        if not (0 <= a < 1 << 28 and 0 <= b < 1 << 28):
            raise ValueError("Magcard word outside the 28-bit range")
        result += ((a << 28) | b).to_bytes(7, "big")
    if slot:
        result += ET.tostring(slot[0], encoding="utf-8")
    return result


def pack_cards(model, files, inventory):
    data = bytearray()
    keys = {}
    notices = []

    def put(block):
        data.extend(block)
        return len(block)

    catalog = []
    for collection in card_collections(model, inventory):
        name = collection["id"]
        base = Path(name)
        source = ET.fromstring(files[base / "manifest.xml"])
        pacs = []
        for pac in source.findall("pac"):
            pacs.append([pac.get("id"), pac.get("name") or pac.get("id")])
        entries = []
        cards = source.findall("card")
        full_titles = {}
        if name.startswith("cards-hp67-97-ul-") and any(c.findtext("title").endswith("...") for c in cards):
            book = name.removeprefix("cards-hp67-97-ul-")
            titles = {number: title for number, title, *_ in programs(book)}
            full_titles = {row[0]: shown_title(number, sides, i, titles)
                           for number, sides in shown_sides(book) for i, row in enumerate(sides)}
        for card in cards:
            pac, side, filename, title = (card.findtext(tag) for tag in ("pac", "id", "file", "title"))
            kind = card.get("kind", "hp65-prog")
            length = put(pack_prog(files[base / filename], keys) if kind == "hp65-prog"
                         else pack_magcard(files[base / filename]))
            # A card that was never printed (NAV1-27A) has no drawing; its slot shows the title and labels.
            art = put(pack_art(files.get(base / (filename + ".vector"), b"")))
            labels = {label.get("key"): label.text for label in card.findall("label")}
            details = [card.findtext("first-track"), labels]
            if title.endswith("...") and side in full_titles:
                details.append(full_titles[side])
            elif not any(details):
                details = []
            entries.append([pac, side, filename, card.findtext("name") or side, title, length, art,
                            card.findtext("provenance"), *details])
        catalog.append([name, pacs, entries, source.get("media")])
        for filename in sorted(LICENSE_FILES & collection["files"].keys()):
            notices.append((f"{name} {filename}", files[base / filename].decode("utf-8")))
    metadata = json.dumps([list(keys), catalog], ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    return struct.pack("<I", len(metadata)) + metadata + data, notices
