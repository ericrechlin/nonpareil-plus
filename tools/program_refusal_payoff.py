#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Count refusals whose recorded missing commands all belong to a proposed rewrite."""
import argparse
from collections import Counter
import csv
import gzip
from pathlib import Path
import re
import unicodedata

MISSING = re.compile(r"Target calculator does not provide (.+)$")
ITEM = re.compile(r"(.+) \(step \d+\)")


def normalize(command):
    command = unicodedata.normalize("NFKC", command).replace("−", "-").casefold()
    return re.sub(r"^[fgh] ", "", " ".join(command.split()))


def missing_commands(message):
    match = MISSING.search(message)
    if match is None:
        return set(), False
    items = [ITEM.fullmatch(part) for part in match[1].split("; ")]
    return {normalize(item[1]) for item in items if item}, not all(items)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("listings", type=Path)
    parser.add_argument("--group", action="append", required=True, metavar="NAME=COMMAND,COMMAND",
                        help="repeat to rank proposed sets by payoff")
    args = parser.parse_args()
    groups = {}
    for spec in args.group:
        name, token, commands = spec.partition("=")
        if not token or not name.strip() or not commands.strip() or name in groups:
            parser.error(f"invalid or duplicate group {spec!r}")
        groups[name] = {normalize(command) for command in commands.split(",") if command.strip()}
    groups["all groups"] = set().union(*groups.values())
    counts = Counter({name: 0 for name in groups})
    complete = Counter()
    named = truncated = refusals = 0
    opener = gzip.open if args.listings.suffix == ".gz" else open
    with opener(args.listings, "rt", newline="") as file:
        for row in csv.DictReader(file, delimiter="\t"):
            if row["status"] != "refused":
                continue
            refusals += 1
            commands, partial = missing_commands(row["message"])
            if not commands:
                continue
            named += 1
            truncated += partial
            for name, translatable in groups.items():
                if commands <= translatable:
                    counts[name] += 1
                    complete[name] += not partial
    print(f"{refusals:,} refusals, {named:,} with named missing commands, {truncated:,} truncated.")
    print("group\tcomplete diagnostics\tincluding truncated diagnostics")
    for name, count in counts.most_common():
        print(f"{name}\t{complete[name]}\t{count}")


if __name__ == "__main__":
    main()
