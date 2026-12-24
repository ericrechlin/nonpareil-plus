#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Extract reproducible keyboard sequences from single-card HP-65 manual examples."""

import sys
from pathlib import Path

KEYS = {
    41: "ENTER", 42: "CHS", 43: "EEX", 44: "CLX",
    51: "-", 52: "7", 53: "8", 54: "9", 61: "+", 62: "4", 63: "5",
    64: "6", 71: "*", 72: "1", 73: "2", 74: "3", 81: "/", 82: "0", 83: ".",
}
DIRECT = {
    24: ("#35 #22", "#24"), 33: ("#33", "#35"), 34: ("#34", "#36"),
    44: ("CLX", "#-51"),
}
SHIFTED = {
    (31, 43): ("#31 #43", "#16 #-53"),  # Clear registers.
    (35, 42): ("#35 #42", "#16 #-22"),  # Radians.
    (35, 43): ("#35 #43", "#16 #-23"),  # Grads.
}


def checkpoints(lines):
    keys = []
    wait = 0
    for line in lines:
        if line.startswith("keys "):
            keys.extend(map(int, line[5:].split()))
        elif line.startswith("wait "):
            wait += int(line[5:])
        elif line.startswith("expect "):
            yield keys, line[7:], wait
            keys = []
            wait = 0
        elif line and not line.startswith(("card ", "#")):
            return


def translated_input(keys):
    first = iter(keys)
    for key in first:
        if key in (31, 32, 35):
            yield SHIFTED[key, next(first, 0)]
        elif key == 21:
            digit = next(first, 0)
            fixed = digit == 83
            if fixed:
                digit = next(first, 0)
            value = KEYS.get(digit, "")
            if not value.isdigit():
                raise KeyError(digit)
            yield (f"#{31 if fixed else 32} #23 #23 {value}",
                   f"#{-11 if fixed else -12} #-63 {value}")
        elif key in DIRECT:
            yield DIRECT[key]
        else:
            value = KEYS[key]
            yield value, value


def recipe(lines):
    cards = [line[5:] for line in lines if line.startswith("card ")]
    if len(cards) != 1:
        return []
    records = []
    for keys, answer, wait in checkpoints(lines):
        staged = []
        pending = []
        operand = False
        for key in keys:
            if key in (31, 32, 33, 34, 35) or operand:
                pending.append(key)
                operand = not operand and key in (31, 32, 33, 34, 35)
            elif 11 <= key <= 15 or key == 84:
                entry = chr(ord("A") + key - 11) if key != 84 else "R"
                staged.append((entry, pending))
                pending = []
            else:
                pending.append(key)
        if pending:
            staged.append(("K", pending))
        converted = []
        try:
            for entry, segment in staged:
                inputs = [" ".join(f"#{key}" for key in segment)]
                inputs.extend(" ".join(keys) for keys in zip(*translated_input(segment)))
                if len(inputs) == 1:
                    inputs.extend(("", ""))
                if any(len(tokens) >= 256 for tokens in inputs):
                    raise KeyError("key sequence too long")
                converted.append((entry, inputs))
        except KeyError:
            break  # Keep earlier complete checkpoints only.
        for index, (entry, inputs) in enumerate(converted):
            records.append((cards[0], "0" if records else "1", entry, *inputs,
                            answer if index == len(converted) - 1 else "",
                            wait if index == len(converted) - 1 else 0))
    return records


if __name__ == "__main__":
    seen = set()
    for name in sys.argv[1:]:
        records = tuple(recipe(Path(name).read_text().splitlines()))
        if records not in seen:
            seen.add(records)
            for row in records:
                print(*row, sep="\t")
