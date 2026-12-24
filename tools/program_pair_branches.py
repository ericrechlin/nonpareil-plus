#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Count branch-only encoding opportunities without changing a translator."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re

from program_pair_audit import Driver, inventory, refusal_reason, writer
from program_pair_diagnose import read_rows

BRANCH = re.compile(r"(GTO|GSB)(@?)([.0-9A-Ea-e]+)$")
LABEL = re.compile(r"LBL([.0-9A-Ea-e]+)$")
# The loader uses zero for models without a fixed program allocation.
# These are empty-memory ceilings, independent of data register use.
SHARED_MEMORY_CEILINGS = {
    "11c": 203, "15c": 448, "15c-192": 1344, "16c": 203,
    "16c-extended": 999, "34c": 210,
}


def commands(driver, model):
    catalog = {}
    for row in driver.call(("catalog", model)):
        if row[0] == "cmd":
            catalog.setdefault(row[1], 1 + row[2].count("|"))
    return catalog


def slots(names):
    return {match[1] for name in names if (match := LABEL.fullmatch(name))}


def assess(instructions, names, limit):
    """Allocate unique labels or resolve addresses, keeping all other opcodes."""
    if not instructions or not names:
        return "no keystroke encoder"
    branches = [(i, BRANCH.fullmatch(name)) for i, name in enumerate(instructions)]
    branches = [(i, match) for i, match in branches if match]
    labels = [(i, match[1]) for i, name in enumerate(instructions)
              if (match := LABEL.fullmatch(name))]
    if len({name for _, name in labels}) != len(labels):
        return "repeated-label search needs ROM validation"
    named = {name: i for i, name in labels}
    available = slots(names)
    widths = {}
    added = {}
    addresses = {}
    source_steps = {step: i for i, step in enumerate(instructions.steps)}
    needs_label = any(BRANCH.fullmatch(name) and "@" not in name for name in names)
    has_calls = any(match[1] == "GSB" for _, match in branches)
    if needs_label and not available and labels:
        return "target has no label definitions"
    if needs_label:
        allocation = {name: name for _, name in labels if name in available}
        free = sorted(available - set(allocation.values()))
        for _, name in labels:
            if name not in allocation:
                if not free:
                    return "insufficient distinct labels"
                allocation[name] = free.pop(0)
        for i, name in labels:
            widths[i] = names["LBL" + allocation[name]]
    else:
        for i, _ in labels:
            if i and "?" in instructions[i - 1]:
                return "removing a label would change a skip"
            widths[i] = 0

    for i, match in branches:
        op, absolute, operand = match.groups()
        if absolute and operand == "0":
            if "GTO@0" in names and op == "GTO":
                widths[i] = names["GTO@0"]
            elif op == "GTO" and not has_calls and "RTN" in names:
                widths[i] = names["RTN"]
            else:
                return "stop at step zero needs a semantic rewrite"
            continue
        if absolute:
            destination = source_steps.get(int(operand))
        else:
            destination = named.get(operand)
        if destination is None:
            return "undefined or out-of-listing destination"
        if needs_label:
            if absolute:
                if destination and "?" in instructions[destination - 1]:
                    return "inserting a label would change a skip"
                if destination not in added:
                    if not free:
                        return "insufficient distinct labels"
                    added[destination] = free.pop(0)
                encoded = op + added[destination]
            else:
                encoded = op + allocation[operand]
        else:
            encoded = op + "@1"
            addresses[i] = op, destination
        if encoded not in names:
            return "target lacks this branch or subroutine call"
        widths[i] = names[encoded]
    for i, name in enumerate(instructions):
        if i in widths:
            continue
        if name not in names:
            return f"other instruction {name or '(unknown)'}"
        widths[i] = names[name]
    size = 0
    positions = {}
    for i in range(len(instructions)):
        if i in added:
            size += names["LBL" + added[i]]
        positions[i] = size + 1
        size += widths[i]
    for op, destination in addresses.values():
        if positions[destination] > size or f"{op}@{positions[destination]}" not in names:
            return "branch address exceeds the target range"
    if size > limit:
        return "target capacity"
    return "branch-only encoding fits"


class Instructions(list):
    def __init__(self, records):
        super().__init__(r[2] for r in records if r[0] == "step")
        self.steps = [int(r[1]) for r in records if r[0] == "step"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("calculators", type=Path)
    parser.add_argument("listings", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--shard", default="0/1")
    args = parser.parse_args()
    index, total = map(int, args.shard.split("/"))
    args.destination.mkdir(parents=True, exist_ok=True)
    grouped = defaultdict(list)
    for row in read_rows(args.listings):
        if row["status"] == "refused" and refusal_reason(row) == "Branch addressing, local label or return":
            grouped[row["program"], row["source"]].append(row["target"])
    programs = {(p.name, p.model): p for p in inventory(args.calculators.resolve().parent)[0]}
    counts = defaultdict(Counter)
    with (args.destination / "driver.log").open("w", encoding="utf-8") as log, \
         (args.destination / "branch-listings.tsv").open("w", encoding="utf-8") as raw:
        driver = Driver(args.binary.resolve(), args.calculators.resolve(), log)
        try:
            catalogs = {m: commands(driver, m) for m in driver.models}
            output = writer(raw, ("source", "target", "program", "outcome"))
            for identity, targets in list(grouped.items())[index::total]:
                program, source = identity
                instructions = Instructions(driver.call(programs[identity].request("dump")))
                for target in targets:
                    capacity = (driver.capacity.get(target, 0) or
                                SHARED_MEMORY_CEILINGS.get(target, 100 if target == "65" else 0))
                    outcome = assess(instructions, catalogs.get(target, {}), capacity)
                    output.writerow((source, target, program, outcome))
                    counts[source, target][outcome] += 1
        finally:
            driver.close()
    with (args.destination / "branch-pairs.tsv").open("w", encoding="utf-8") as file:
        output = writer(file, ("source", "target", "branch_refusals", "branch_only_encoding_fits"))
        for pair, results in sorted(counts.items()):
            output.writerow((*pair, sum(results.values()), results["branch-only encoding fits"]))


if __name__ == "__main__":
    main()
