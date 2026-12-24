#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate the HP-41 card index from real card-reader and execution results."""
import argparse
import csv
from collections import defaultdict
import hashlib
import json
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("survey", type=Path)
    parser.add_argument("published", type=Path)
    parser.add_argument("table", type=Path)
    parser.add_argument("--reader", type=Path, default=Path("roms/41-modules/CARD-RDR.MOD"))
    parser.add_argument("--recipes", type=Path, required=True, help="Published keystroke recipes used for replay")
    parser.add_argument("--checked", type=Path, help="Paths with complete execution evidence")
    args = parser.parse_args()
    expected = defaultdict(set)
    with args.recipes.open(newline="") as stream:
        for line, row in enumerate(csv.reader(stream, delimiter="\t"), 1):
            if row[-1]:
                expected[row[0]].add(line)
    matches = defaultdict(set)
    different = set()
    with args.published.open(newline="") as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            path, trial = row["path"], int(row["trial"])
            if trial not in expected[path]:
                raise ValueError(f"Unknown published checkpoint for {path}: {trial}")
            if row["verdict"] == "match":
                matches[path].add(trial)
            elif row["verdict"] == "different":
                different.add(path)
    checked = set(args.checked.read_text().splitlines()) if args.checked else set()
    index = {}
    for pack in sorted(args.survey.glob("cards-hp65-*.log")):
        for line in pack.read_text().splitlines():
            fields = line.split("\t")
            if not line.startswith("pacs/") or len(fields) != 6:
                continue
            path, prior, tracks, length, reason, code = fields
            key = hashlib.sha256(Path(path).read_bytes()).hexdigest()
            examples = (2 if matches[path] == expected[path] else 1) if matches[path] else 0
            if path in different:
                entry = (0, 0, "", "", "A published example gives a different answer on the HP-41.")
            elif int(length):
                if len(bytes.fromhex(code)) != int(length) or tracks not in ("1", "2"):
                    raise ValueError(f"Inconsistent reader output for {path}")
                entry = (2 if path in checked else 1, examples, Path(path).name if examples else "", code, "")
            else:
                entry = (0, 0, "", "", reason if prior == "0" else
                         "The HP-41 card reader could not translate this program.")
            if key in index and index[key] != entry:
                old = index[key]
                if old[0] != entry[0]:
                    entry = min(old, entry)
                elif old[3:] == entry[3:] and not (old[1] and entry[1]):
                    entry = max(old, entry)
                else:
                    raise ValueError(f"Conflicting reader output for {path}")
            index[key] = entry
    reader_digest = hashlib.sha256(args.reader.read_bytes()).hexdigest()
    with args.table.open("w", encoding="utf-8") as stream:
        print("/* SPDX-License-Identifier: GPL-2.0-or-later */", file=stream)
        print("/* Generated from the HP-41 card reader audit. */", file=stream)
        print(f'static const char stock_reader[] = "{reader_digest}";', file=stream)
        print("static const hp41_card_verdict hp41_card_verdicts[] = {", file=stream)
        for key, (verdict, examples, example_file, code, reason) in sorted(index.items()):
            print(f'  {{ "{key}", {verdict}, {examples}, {json.dumps(example_file)}, {json.dumps(code)}, {json.dumps(reason)} }},', file=stream)
        print("};", file=stream)


if __name__ == "__main__":
    main()
