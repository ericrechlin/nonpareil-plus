#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the installed memory from legacy and current Program Library probes."""
import argparse
import csv
import hashlib
from itertools import zip_longest
from pathlib import Path
import xml.etree.ElementTree as ET


def cases(manifest):
    entries = [(book.get("id"), entry) for book in ET.parse(manifest).findall("./book")
               for entry in book.findall("program")]
    return entries, {(i, placement): (entry.get("model"), entry.get("file"))
                     for i, (_, entry) in enumerate(entries)
                     for placement in range(2 if entry.get("format") == "hp41" else 1)}


def read_dump(paths, expected):
    result = {}
    for path in paths:
        with path.open(encoding="utf-8") as rows:
            for line in rows:
                fields = line.rstrip("\n").split("\t", 4)
                if not fields[0].isdigit():
                    continue
                index, placement, model, file, memory = fields
                key = (int(index), int(placement))
                if expected.get(key) != (model, file) or key in result:
                    raise ValueError(f"{path}: unexpected or repeated case {key}: {file}")
                result[key] = memory
    if result.keys() != expected.keys():
        raise ValueError(f"Missing capture for {len(expected.keys() - result.keys())} cases")
    return result


def compare(left, right):
    if left.startswith("FAIL:") or right.startswith("FAIL:"):
        return "failed", f"legacy={left if left.startswith('FAIL:') else 'loaded'}; new={right if right.startswith('FAIL:') else 'loaded'}", ""
    dates = []
    images = []
    for image in (left, right):
        words = image.split()
        dates.append(next((w for w in words if w.startswith("date=")), ""))
        images.append([w for w in words if not w.startswith("date=")])
    for a, b in zip_longest(*images):
        if a != b:
            return "different", f"legacy {a or 'missing'}, new {b or 'missing'}", ""
    date_note = "" if dates[0] == dates[1] else f"legacy {dates[0]}, new {dates[1]}"
    return "equal", date_note, hashlib.sha256(" ".join(images[0]).encode("ascii")).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original_manifest", type=Path)
    parser.add_argument("candidate_manifest", type=Path)
    parser.add_argument("report", type=Path)
    parser.add_argument("--original", nargs="+", type=Path, required=True)
    parser.add_argument("--candidate", nargs="+", type=Path, required=True)
    args = parser.parse_args()
    before, expected = cases(args.original_manifest)
    after, keys = cases(args.candidate_manifest)
    if keys != expected:
        raise ValueError("The candidate changed the library entries or program placements")
    for (old_book, old), (new_book, new) in zip(before, after, strict=True):
        if (old_book != new_book or old.findtext("note") != new.findtext("note") or
                {k: v for k, v in old.attrib.items() if k != "sha256"} !=
                {k: v for k, v in new.attrib.items() if k != "sha256"}):
            raise ValueError(f"The candidate changed catalog metadata for {old.get('file')}")
        raw = old.get("format") == "hp75raw"
        if (old.get("sha256") == new.get("sha256")) != raw:
            raise ValueError(f"Expected only native LEX files to keep their hashes: {old.get('file')}")
    original = read_dump(args.original, expected)
    candidate = read_dump(args.candidate, expected)
    failures = 0
    with args.report.open("w", encoding="utf-8", newline="") as report:
        writer = csv.writer(report, delimiter="\t", lineterminator="\n")
        writer.writerow(("Book", "File", "Firmware", "Placement", "Result",
                         "First difference or date metadata", "Memory SHA-256"))
        for key, (model, file) in expected.items():
            result, difference, digest = compare(original[key], candidate[key])
            failures += result != "equal"
            writer.writerow((before[key[0]][0], file, model, key[1], result, difference, digest))
    print(f"{len(expected) - failures}/{len(expected)} memory comparisons passed across {len(before)} entries")
    return bool(failures)


if __name__ == "__main__":
    raise SystemExit(main())
