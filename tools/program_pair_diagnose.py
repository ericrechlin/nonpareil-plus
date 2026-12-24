#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Replay and trace first-difference scenarios from the program pair audit."""
import argparse
import csv
from decimal import Decimal
import gzip
from pathlib import Path
import re
import tempfile

from hp65_audit_report import bcd, numeric
from program_pair_audit import (
    Driver, Keyboard, ROOT, adapt_script, example_script, inventory, writer,
)

KEY_LINE = re.compile(r" / (?=(?:keys|alpha|xeq|wait|switch|stop|print):)")


def read_rows(path):
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "rt", encoding="utf-8") as file:
        yield from csv.DictReader(file, delimiter="\t")


def within(value, expected):
    shown, printed = numeric(value), numeric(expected)
    if shown is None or printed is None:
        return value.strip().rstrip(".").casefold() == expected.strip().rstrip(".").casefold()
    return abs(shown - printed) <= abs(printed) * Decimal(".005")


def cohort(row):
    if row["example"] == "sample":
        return "sample"
    if not within(row["source_answer"], row["expected"]):
        return "source misses"
    if within(row["target_answer"], row["expected"]):
        return "both within 0.5%"
    return "target misses"


def prefix(text, checkpoint):
    lines = text.splitlines()
    found = 0
    for index, line in enumerate(lines, 1):
        if "=>" in line or line.startswith("print:"):
            found += 1
            if found == checkpoint:
                return "\n".join(lines[:index]) + "\n"
    raise ValueError(f"script has fewer than {checkpoint} checkpoints")


def scripts(program, row, keyboards):
    checkpoint = int(row["checkpoint"])
    example = ROOT / row["example"]
    if row["example"] == "sample":
        original = "keys: 1 ENTER 2 ENTER 3 ENTER 4 R/S => 0"
    else:
        original = example_script(example, program, keyboards[program.model])
    source, _, _ = adapt_script(original, program.model, program.model, keyboards)
    source = prefix(source, checkpoint)
    if program.model == "65" and example.suffix == ".examples":
        source = "# classic-card-timing\n" + source
    target = "\n".join(KEY_LINE.split(row["target_keys"])) + "\n"
    return source, target


def trace(driver, program, model, text, scratch, operation="trace"):
    scratch.write_text(text, encoding="utf-8")
    return driver.call(program.request(operation, model, scratch))


def dump(driver, program, model):
    rows = driver.call(program.request("dump", model))
    slots = {(int(row[1]), int(row[2])): row[3] for row in rows if row[0] == "slot-step"}
    return slots or {(0, int(row[1])): row[2] for row in rows if row[0] == "step"}


def display_candidate(row):
    shown, expected = numeric(row["target_answer"]), numeric(row["source_answer"])
    if shown is None or expected is None or row["example"] == "sample":
        return False
    if re.sub(r"\s+", "", row["target_answer"]) == row["source_answer"].strip():
        return True
    place = Decimal(1).scaleb(shown.as_tuple().exponent)
    return abs(shown - expected) <= place


def display_probes(driver, selected, programs, destination):
    keyboards = {model: Keyboard(driver, model) for model in (*driver.models, "41cx")}
    with tempfile.TemporaryDirectory(dir=destination, prefix="probes-") as temp, \
         (destination / "display-probes.tsv").open("w", encoding="utf-8") as file:
        scratch = Path(temp).resolve() / "trace.script"
        output = writer(file, ("id", "program", "source", "target", "example", "checkpoint",
                               "source_display", "target_display", "source_raw", "target_raw",
                               "outcome"))
        for ordinal, row in selected:
            if not display_candidate(row):
                continue
            program = programs[row["program"], row["source"]]
            try:
                source_script, target_script = scripts(program, row, keyboards)
            except (OSError, ValueError):
                continue
            words = []
            for model, text in ((row["source"], source_script), (row["target"], target_script)):
                records = trace(driver, program, model, text, scratch, operation="run")
                words.append(next((bcd(r[1]) for r in records if r[0] == "result-x"), None))
            source, target = words
            if source is None or target is None:
                outcome = "unreadable numeric register"
            elif source == target:
                outcome = "same stored result"
            elif (printed := numeric(row["expected"])) is not None and \
                    abs(printed - source) <= Decimal(1).scaleb(printed.as_tuple().exponent) and \
                    abs(source - target) <= Decimal(1).scaleb(printed.as_tuple().exponent):
                outcome = "stored results agree at printed precision"
            else:
                outcome = "stored results differ"
            output.writerow((ordinal, *[row[k] for k in ("program", "source", "target", "example",
                                                          "checkpoint", "source_answer", "target_answer")],
                             source, target, outcome))
            file.flush()


def collect_traces(driver, selected, programs, destination, representative):
    keyboards = {model: Keyboard(driver, model) for model in (*driver.models, "41cx")}
    with tempfile.TemporaryDirectory(dir=destination, prefix="scripts-") as temp, \
         (destination / "trace-index.tsv").open("w", encoding="utf-8") as index:
        scratch = Path(temp).resolve() / "trace.script"
        output = writer(index, ("id", "source", "target", "program", "example", "checkpoint", "cohort",
                                "source_events", "target_events", "message"))
        for ordinal, row in selected:
            source, target = row["source"], row["target"]
            program = programs[row["program"], source]
            message = ""
            counts = []
            try:
                source_script, target_script = scripts(program, row, keyboards)
                for side, model, text in (("source", source, source_script), ("target", target, target_script)):
                    directory = destination / "traces" / str(ordinal)
                    directory.mkdir(parents=True, exist_ok=True)
                    (directory / (side + ".script")).write_text(text, encoding="utf-8")
                    listing = dump(driver, program, "-" if side == "source" else model)
                    records = trace(driver, program, model, text, scratch)
                    with (directory / (side + ".tsv")).open("w", encoding="utf-8") as file:
                        data = csv.writer(file, delimiter="\t", lineterminator="\n")
                        for r in records:
                            if r[0] == "fetch":
                                r.insert(4, listing.get((int(r[2]), int(r[3])), ""))
                            data.writerow(r)
                    counts.append(sum(r[0] == "fetch" for r in records))
            except (ValueError, OSError) as exc:
                message = str(exc)
            output.writerow((ordinal, source, target, program.name, row["example"], row["checkpoint"],
                             cohort(row), *(counts + [""] * (2 - len(counts))), message))
            index.flush()
        print(f"Traced {len(selected)} {'pair representatives' if representative else 'scenarios'}", flush=True)


STATE_FIELD = re.compile(r"(?:^| )([SFRN]) (Last X|n \(Σ\)|\S+) (.*?)(?= [SFRN] |$)")
STORAGE = re.compile(r"^(STO[+*/-]?|RCL|X<>)(?:\s+)?(\.?\d+|[A-E]|I)$")
ALIASED = {
    "ENTER^": "ENTER", "RDN": "RDOWN", "R^": "RUP", "STOP": "R/S",
    "Σ+": "SIGMA+", "Σ-": "SIGMA-", "SDEV": "STDDEV", "CLRG": "CLREG",
    "CLΣ": "CLSIGMA", "GRAD": "GRD", "PRX": "PRTX",
    "HMS": "H->H.MS", "HR": "H<-H.MS", "R-P": "R->P", "P-R": "R<-P",
    "D-R": "D->R", "R-D": "D<-R",
}


def command_class(command):
    name = ALIASED.get(command, command)
    if re.match(r"7[A-Z]", name):  # 82104A compatibility function
        name = ALIASED.get(name[1:], name[1:])
    if re.fullmatch(r"(?=.*\d)[ .0-9E+\-]+", name):
        return "number"
    if name == "EEX":
        return "number"
    if match := STORAGE.fullmatch(name):
        return match[1]
    if name.startswith(("FS?", "FC?")) or re.fullmatch(r"F\d\?", name):
        return "flag test"
    if name.startswith(("GTO", "XEQ", "GSB")):
        return "GTO" if name.startswith("GTO") else "call"
    if name.startswith(("SF ", "CF ")) or re.fullmatch(r"[SC]F\d", name):
        return name[:2]
    if name.startswith(("FIX", "SCI", "ENG", "DSP")):
        return "display format"
    return name.removesuffix(":SKIP2").replace("#", "!=")


def trace_states(path):
    states = []
    for row in read_trace(path):
        if row[0] != "fetch":
            continue
        state = {f"{m[1]} {m[2]}": m[3].strip() for m in STATE_FIELD.finditer(row[-1])}
        raw_x = next((field[8:] for field in row[6:-1] if field.startswith("X.fetch=")), "")
        state["S X raw"] = raw_x
        states.append((int(row[3]), row[4], state))
    return states


def read_trace(path):
    with path.open(encoding="utf-8") as file:
        return list(csv.reader(file, delimiter="\t"))


def alignable(states):
    result = []
    prior = "?"
    for state in states:
        name = state[1]
        kind = command_class(name)
        if not name or name.startswith("LBL") or name == "NOP":
            continue
        if kind == "number" and prior == "number":
            continue
        result.append((kind, *state))
        prior = kind
    return result


def value(value_text):
    if not value_text or len(value_text) > 32 or not re.fullmatch(r"[+\-\d.,Ee ]+", value_text):
        return None
    return numeric(value_text)


def difference(left, right, tolerance=Decimal(".005")):
    x, y = value(left), value(right)
    if x is None or y is None:
        return False
    return abs(x-y) > max(abs(x), abs(y), Decimal("1")) * tolerance


def operand_row(operand):
    if operand.startswith(".") and operand[1:].isdigit():
        return "R R" + operand
    if operand.isdigit():
        return "R R" + str(int(operand))
    return "R " + operand


def first_boundary(source, target):
    """Report concrete differences at correlated dispatch boundaries.

    A heuristic correlation is useful evidence of where to inspect. It is
    insufficient by itself to decide whether a source input, translation, or
    target ROM operation caused the difference.
    """
    a, b = alignable(source), alignable(target)
    if not a or not b:
        return "entry or execution stopped before a common dispatch", a[0] if a else None, b[0] if b else None, ""
    if a[0][0] != b[0][0]:
        return "entry dispatch differs", a[0], b[0], ""
    for index, (left, right) in enumerate(zip(a, b)):
        kind, _, op, ls = left
        other, _, opt, rs = right
        prev_l = a[index - 1] if index else None
        prev_r = b[index - 1] if index else None
        if kind != other:
            group = "instruction streams diverge"
            if prev_l and (prev_l[0] in ("flag test", "GTO", "call", "RTN") or "?" in prev_l[0]):
                group = "branch or predicate changes the next dispatch"
            return group, left, right, ("after " + prev_l[2] + " / " + prev_r[2]) if prev_l else ""
        if prev_l and prev_l[0] in ("ISZ", "DSZ", "STO", "SIGMA+", "SIGMA-", "STO+", "STO-", "STO*", "STO/"):
            changed = []
            for register in ("R R0", "R R1", "R R2", "R R3", "R R4", "R R5", "R R6", "R R7",
                             "R R.0", "R R.1", "R R.2", "R R.3", "R R.4", "R R.5"):
                old_l = prev_l[3].get(register, "")
                old_r = prev_r[3].get(register, "")
                v_l, v_r = ls.get(register, ""), rs.get(register, "")
                if difference(v_l, v_r) and (difference(old_l, v_l) or difference(old_r, v_r)):
                    changed.append(f"{register[2:]} {v_l} / {v_r}")
            if changed:
                group = {"SIGMA+": "statistics update uses different registers",
                         "SIGMA-": "statistics update uses different registers",
                         "ISZ": "loop counter writes different registers",
                         "DSZ": "loop counter writes different registers"}.get(prev_l[0],
                                                                            "storage results diverge")
                return group, prev_l, prev_r, "; ".join(changed)
        match, match_t = STORAGE.fullmatch(op), STORAGE.fullmatch(opt)
        if kind == "RCL" and match and match_t:
            key_l, key_r = operand_row(match[2]), operand_row(match_t[2])
            vl, vr = ls.get(key_l, ""), rs.get(key_r, "")
            if difference(vl, vr):
                return "register read sees different operands", left, right, f"{key_l} {vl} / {key_r} {vr}"
        differences = [f"{k[2:]} {ls[k]} / {rs[k]}" for k in ("S Y", "S Z", "S T")
                       if k in ls and k in rs and difference(ls[k], rs[k])]
        if differences:
            return "stack values diverge", prev_l or left, prev_r or right, "; ".join(differences)
    if len(a) != len(b):
        return "one ROM stops before the next instruction", a[min(len(a), len(b)) - 1], \
            b[min(len(a), len(b)) - 1], f"{len(a)} / {len(b)} comparable dispatches"
    return "no earlier difference established", a[-1], b[-1], ""


def trace_boundaries(destination):
    with (destination / "first-boundary.tsv").open("w", encoding="utf-8") as file:
        output = writer(file, ("id", "source", "target", "program", "example", "checkpoint",
                               "observation", "source_instruction", "target_instruction", "values"))
        for row in read_rows(destination / "trace-index.tsv"):
            directory = destination / "traces" / row["id"]
            source = directory / "source.tsv"
            target = directory / "target.tsv"
            if not (source.is_file() and target.is_file()):
                continue
            cause, a, b, values = first_boundary(trace_states(source), trace_states(target))
            output.writerow((*[row[key] for key in ("id", "source", "target", "program", "example", "checkpoint")],
                             cause, f"{a[1]} {a[2]}" if a else "", f"{b[1]} {b[2]}" if b else "", values))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("calculators", type=Path)
    parser.add_argument("differences", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--representatives", action="store_true")
    parser.add_argument("--display-probes", action="store_true")
    parser.add_argument("--filter", default="")
    parser.add_argument("--shard", default="0/1")
    args = parser.parse_args()
    index, total = map(int, args.shard.split("/"))
    args.destination.mkdir(parents=True, exist_ok=True)
    assets = args.calculators.resolve()
    programs = {(p.name, p.model): p for p in inventory(assets.parent)[0]}
    candidates = list(enumerate(read_rows(args.differences), 1))
    selected = [(i, r) for i, r in candidates if args.filter in r["program"]]
    if args.representatives:
        first = {}
        for i, row in selected:
            pair = row["source"], row["target"]
            if pair not in first or (cohort(first[pair][1]) != "target misses" and
                                     cohort(row) == "target misses"):
                first[pair] = i, row
        selected = list(first.values())
    with (args.destination / "driver.log").open("w", encoding="utf-8") as log:
        driver = Driver(args.binary.resolve(), assets, log)
        try:
            if args.display_probes:
                display_probes(driver, selected[index::total], programs, args.destination)
            else:
                collect_traces(driver, selected[index::total], programs, args.destination, args.representatives)
                trace_boundaries(args.destination)
        finally:
            driver.close()


if __name__ == "__main__":
    main()
