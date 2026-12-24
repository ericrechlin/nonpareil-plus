#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Release check of every packaged card against the original media and art."""
import argparse
import base64
from pathlib import Path
import re
import xml.etree.ElementTree as ET

from playwright.sync_api import sync_playwright

from pack import runtime_files
from card_pack import card_collections
from replay import clean_offline, offline


def media_signature(model, data):
    if model == "65":
        lines = [line.strip() for line in data.splitlines() if line.strip()]
        protect = lines[0] == b"PROTECT"
        if protect:
            lines.pop(0)
        tag, count = lines.pop(0).split()
        assert tag == b"PROG"
        codes = [b" ".join(re.sub(rb"^\d+:\s*", b"", line).split()) for line in lines[:int(count)]]
        assert int(count) == len(codes)
        label = re.search(rb"(?m)^CARD NP-LABEL\r?\n", data)
        lettering = ET.canonicalize(data[label.end():]) if label else ""
        return protect, codes, lettering
    root = ET.fromstring(data)
    assert root.attrib["version"] == "1.0"
    assert root.attrib["word-size"] == "28" and root.attrib["word-count"] == "34"
    words = [int(node.text, 16) for node in root.findall("word")]
    assert len(words) == 34
    lettering = root.find("card-slot")
    return (root.get("write-protect") == "1", words,
            ET.canonicalize(ET.tostring(lettering)) if lettering is not None else "")


CHECK_COLLECTION = """async rows => {
  const catalog = await openCardArchive();
  const width = 258, height = 40;
  const rendered = path => {
    const pixels = call("card_preview", "number", path, 0, width, height);
    if (!pixels) throw Error("Could not draw " + path);
    return new Uint32Array(engine.HEAPU8.buffer, pixels, width * height);
  };
  return rows.map(([pac, id, file, art]) => {
    const entry = catalog.identities.get(cardIdentity(pac, id, file));
    if (!entry) throw Error("Missing packaged card " + id);
    if (!art) {
      if (entry.art.length || call("card_preview", "number", stageCardArt(entry), 0, width, height))
        throw Error("Unexpected drawing for " + entry.path);
      return decodeCardMedia(entry.media, catalog.keys);
    }
    stageCardArt(entry);
    const packed = rendered(entry.path).slice();
    engine.FS.writeFile("/source-card.vector", bytes(art));
    const source = rendered("/source-card");
    if (source.every(pixel => !pixel) || packed.some((pixel, i) => pixel !== source[i]))
      throw Error("Card pixels differ for " + entry.path);
    return decodeCardMedia(entry.media, catalog.keys);
  });
}"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--files", type=Path, required=True)
    args = parser.parse_args()
    sources, inventory = runtime_files()
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch(headless=True)
        for model in ("65", "67", "97"):
            context = browser.new_context(offline=True)
            file = args.files.resolve() / f"{model}.html"
            page, requests, errors = offline(context, file)
            count = drawn = 0
            for collection in card_collections(model, inventory):
                folder = Path(collection["id"])
                expected = collection["cards"]
                rows = [[entry["pac"], entry["id"], entry["file"],
                         base64.b64encode(sources.get(folder / (entry["file"] + ".vector"), b"")).decode()]
                        for entry in expected]
                actual = page.evaluate(CHECK_COLLECTION, rows)
                for card, decoded in zip(expected, actual, strict=True):
                    path = folder / card["file"]
                    assert media_signature(model, decoded.encode()) == media_signature(model, sources[path]), path
                count += len(actual)
                drawn += sum(bool(row[3]) for row in rows)
            assert page.evaluate("bundledCards.identities.size") == count
            clean_offline(requests, errors, file)
            print(f"HP-{model}: {count} card media images and {drawn} vector drawings match", flush=True)
            context.close()
        browser.close()


if __name__ == "__main__":
    main()
