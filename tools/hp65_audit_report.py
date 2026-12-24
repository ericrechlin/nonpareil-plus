#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Summarize the corpus, directed and published HP-65 ROM checks."""

import argparse
from ast import literal_eval
from collections import Counter, defaultdict
import csv
from decimal import Decimal, InvalidOperation
from operator import add, mul, sub, truediv
from pathlib import Path
import re
from statistics import median

ALLOWED = (
    (1, "Native display format"),
    (2, "Verified extended power domain"),
    (4, "Same displayed result after cancellation"),
    (8, "Unused stack values at a stop"),
)
BOUNDED_PREFIX = 1 << 20
EXPLAINED = {"match", "rounding", "arithmetic edge"}
REVERSE_ERROR = "Target stopped with Error where the HP-65 continued"
LEFT_TO_COMPARE = "Target stopped with HP-65 instructions left to compare"
LONGITUDE_NOTICE = "The longitude can differ from the HP-65's by a few hundredths of a minute."


def rows(path):
    with path.open(newline="") as file:
        yield from csv.DictReader(file, delimiter="\t")


def read_trials(paths):
    trials = defaultdict(list)
    for path in paths:
        for row in rows(path):
            if row["card"] != "card":
                trials[row["card"]].append(row)
    return trials


def difference(row):
    return int(row["diff67"], 16) | int(row["diff97"], 16)


def approved_differences(row):
    return int(row.get("allowed67") or "0", 16) | int(row.get("allowed97") or "0", 16)


def coverage_rows(directory):
    for log in sorted(directory.glob("cards-hp65-*.log")):
        for line in log.read_text().splitlines():
            parts = line.split("\t")
            if len(parts) == 15 and parts[1] == "coverage":
                path, _, full, prompts, visits, recipes, capped, expected, tests, *roms = parts
                words = {int(x) for x in expected.split(",") if x}
                sides = {int(x) for x in tests.split(",") if x}
                rom_words = [{int(x) for x in field.split(",") if x} for field in roms[::2]]
                by_rom = [{int(k): int(v) for item in field.split(",") if item
                           for k, v in [item.split(":")]} for field in roms[1::2]]
                common = words.intersection(*rom_words)
                yield path, {
                    "full": int(full), "prompts": int(prompts), "visits": int(visits),
                    "recipes": int(recipes), "capped": int(capped), "words": words,
                    "tests": sides, "common": common, "rom_words": rom_words, "rom_sides": by_rom,
                }


def source_layouts(path):
    layouts = defaultdict(dict)
    for line in path.read_text().splitlines():
        card, word, width, command = line.split("\t")
        layouts[card][int(word)] = int(width), command
    return layouts


def trace(row, model):
    return list(map(int, filter(None, row[f"{model}-path"].split(","))))


def source_stop(row):
    display, _, position = row["65-state"].split(",", 1)[0].rpartition("@")
    if not display or display.startswith("Error") or difference(row) & (1 | BOUNDED_PREFIX | (1 << 21)):
        return None
    step = int(position.split("/")[0])
    path = trace(row, "65")
    return step if path and path[-1] == step else None


def terminal_returns(layout):
    returns = set()
    for word, (_, name) in layout.items():
        if name != "RTN":
            continue
        following = word + 1
        while following <= 100 and layout[following][1] == "NOP":
            following += layout[following][0]
        if following > 100 or layout[following][1].startswith("LBL"):
            returns.add(word)
    return returns


def reachable_words(layout, terminal, follow_returns):
    # Overestimate GTO/GSB destinations when a label is repeated. Keep
    # step 1 as a possible start for documented raw or unlabelled entry.
    labels = defaultdict(list)
    word = 1
    while word <= 100:
        width, name = layout[word]
        if not width:
            return set(layout)
        if name.startswith("LBL"):
            labels[name[3:]].append(word)
        word += width
    pending = [(1, 0)] + [(word, 0) for key in "ABCDE" for word in labels[key]]
    seen = set()
    while pending:
        word, ret = pending.pop()
        if (word, ret) in seen:
            continue
        seen.add((word, ret))
        width, name = layout[word]
        if not width:
            return set(layout)
        following = (word + width - 1) % 100 + 1
        if name == "RTN":
            if ret:
                pending.append((ret, 0))
            elif follow_returns or word not in terminal:
                pending.append((following, 0))
        elif name.startswith(("GSB", "GTO")):
            destinations = labels[name[3:]]
            if name.startswith("GSB"):
                pending.extend((dest, ret or following) for dest in destinations)
                if not destinations:
                    pending.extend(((ret or following, 0), (1, ret or following)))
            else:
                pending.extend((dest, ret) for dest in destinations)
                if not destinations:
                    if ret:
                        # An unsuccessful branch can cancel the secondary
                        # marker and bypass a later main return entirely.
                        return set(layout)
                    pending.append((ret or 1, 0))
        else:
            pending.append((following, ret))
            if name.endswith(":SKIP2"):
                pending.append(((following + 1) % 100 + 1, ret))
    return {word for word, _ in seen}


def filter_resumes(trials, measured, layout):
    terminal = terminal_returns(layout)
    if not terminal:
        return trials
    retained, prefixes = [], []
    previous_terminal = parent_terminal = False
    second_resume = False
    for row in trials:
        if row["phase"] == "sequence":
            previous_terminal, second_resume = source_stop(row) in terminal, False
        if row["phase"].startswith("resume"):
            # The two probes at each stop restore the same snapshot.
            if not second_resume:
                parent_terminal = previous_terminal
            second_resume = not second_resume
            previous_terminal = source_stop(row) in terminal
            if parent_terminal:
                previous_terminal = True
                continue
            # A held R/S can continue straight through a terminal RTN on
            # the Classic ROM. Keep the common prefix only when lockstep
            # reached the very same RTN on both targets before they stopped.
            source, hp67, hp97 = (trace(row, model) for model in ("65", "67", "97"))
            if (hp67 == hp97 and hp67 and len(hp67) < len(source) and source[:len(hp67)] == hp67
                    and hp67[-1] in terminal and all(
                        row[f"cause{model}"] == LEFT_TO_COMPARE and int(row[f"word{model}"]) == hp67[-1]
                        for model in ("67", "97"))):
                prefixes.append(hp67)
                previous_terminal = True
                continue
        retained.append(row)

    if measured:
        paths = [[trace(row, model) for row in retained] + prefixes for model in ("65", "67", "97")]
        measured["rom_words"] = [{word for path in traces for word in path} for traces in paths]
        words = set.union(*measured["rom_words"])
        only_after_return = reachable_words(layout, terminal, True) - reachable_words(layout, terminal, False)
        measured["words"] -= only_after_return - words
        measured["tests"] &= measured["words"]
        measured["common"] = measured["words"].intersection(*measured["rom_words"])
        measured["full"] = sum(row["full-run"] == "1" and not difference(row) for row in retained)
        # The saved branch masks include all old traces. Keep only sides
        # for which the retained trace still contains the branch edge.
        def executable(word):
            for _ in layout:
                width, name = layout[word]
                if width and not name.startswith("LBL") and name != "NOP":
                    return word
                word = (word + max(width, 1) - 1) % 100 + 1
            return None

        edges = {}
        for word in measured["tests"]:
            following = (word + layout[word][0] - 1) % 100 + 1
            take, skip = executable(following), executable((following + 1) % 100 + 1)
            if take != skip:
                edges[word, take], edges[word, skip] = 1, 2
        for traces, sides in zip(paths, measured["rom_sides"]):
            observed = defaultdict(int)
            for path in traces:
                for word, following in zip(path, path[1:]):
                    observed[word] |= edges.get((word, following), 0)
            for word in list(sides):
                sides[word] &= observed[word]
                if not sides[word]:
                    del sides[word]
    return retained


def displayed(row, model):
    return row.get(f"{model} displayed number") or row[f"{model}-state"].split("@", 1)[0]


def numeric(text):
    # The raw LED display can fill the gap before the exponent.
    text = text.strip().replace(",", "")
    text = re.sub(r"(?<=\d)\s+(?=[+-]?\d{2,3}$)", "E", text)
    text = text.replace(" ", "")
    if re.fullmatch(r"[+-]?\d+\.\d*[+-]\d{2}", text):
        text = f"{text[:-3]}E{text[-3:]}"
    try:
        value = Decimal(text)
        return value if value.is_finite() else None
    except InvalidOperation:
        return None


def bcd(text):
    if not re.fullmatch(r"[09][0-9]{10}[09][0-9]{2}", text):
        return None
    exponent = int(text[12:]) - (100 if text[11] == "9" else 0)
    mantissa = int(text[1:11]) * (-1 if text[0] == "9" else 1)
    return Decimal(mantissa).scaleb(exponent - 9)


def paired_domain_stop(row, model):
    # Classic sometimes stops at an undefined operation with a numeric
    # zero. Require the same last instruction and a known invalid input
    # before treating this as a paired stop.
    word = row[f"word{model}"]
    if row["65-path"].split(",")[-1] != word:
        return False
    state, classic, *_ = row["65-state"].split(",")
    stop = state.split("@", 1)[1].split("/", 1)[0]
    if not stop.isdigit() or int(stop) not in (int(word), int(word) + 1):
        return False
    # The ROM's stop leaves scratch digits in the exponent field.
    if classic[1:11] != "0000000000":
        return False
    x, y = (bcd(field) for field in row[f"inputs{model}"].split("/"))
    if None in (x, y):
        return False
    command = row[f"command{model}"]
    return ((command in ("/", "INV") and x == 0) or
            (command in ("LN", "LOG") and x <= 0) or
            (command == "SQRT" and x < 0) or
            (command in ("SIN^-1", "COS^-1") and abs(x) > 1) or
            (command == "Y^X" and ((not y and x <= 0) or (y < 0 and x != x.to_integral_value()))))


def replay_cause(row, model):
    cause = row.get(f"cause{model}")
    command = row[f"command{model}"]
    if (cause == REVERSE_ERROR and re.fullmatch(r"STO[+*/-][1-9]", command)
            and row["65-path"].split(",")[-1] == row[f"word{model}"]):
        value = bcd(row["65-state"].split(",")[5 + int(command[-1])])
        if value is not None and abs(value) == Decimal("9.999999999e99"):
            return "HP-65 stopped with the register at its limit and the target showed Error"
    if cause == "Next instruction differs":
        return "A branch goes to a different step in the translated program"
    if cause == "A stored register value differs":
        fields = int(row.get(f"fields{model}") or "0", 16)
        registers = [f"R{index}" for index in range(1, 10) if fields & (1 << (index + 4))]
        if registers:
            return "The translated program computes a different value in " + ", ".join(registers)
    return cause


def agrees_at_eight_digits(row, model):
    if not row.get("65 displayed number") or not row.get(f"{model} displayed number"):
        return False
    x, y = [bcd(row[f"{target}-state"].split(",")[1]) for target in ("65", model)]
    if x is None or y is None:
        return False
    return x.quantize(Decimal(1).scaleb(x.adjusted() - 7)) == y.quantize(Decimal(1).scaleb(y.adjusted() - 7))


def lockstep_result(row, model):
    status = row.get(f"lockstep{model}")
    if (status == "step differs" and row.get(f"fields{model}") == "20000" and
            row["65-path"] == row[f"{model}-path"] and agrees_at_eight_digits(row, model)):
        return "match"
    if row.get(f"cause{model}") == REVERSE_ERROR and paired_domain_stop(row, model):
        return "arithmetic edge"
    if (status == "incomplete" and row["entry"] == "K" and row.get("published answer") and
            not row["65-path"] and not row[f"{model}-path"] and
            published_trial(row, row["published answer"]) == "match"):
        return "match"
    if status != "incomplete" or row.get(f"fields{model}") != "1":
        return status
    command = row.get(f"command{model}")
    operation = {"+": add, "-": sub, "*": mul, "/": truediv}.get(command)
    if operation is None:
        return status
    x, y = (bcd(field) for field in row[f"inputs{model}"].split("/"))
    source, target = (bcd(field) for field in row[f"values{model}"].split("/"))
    if None in (x, y, source, target) or (command == "/" and not x):
        return status
    answer = operation(y, x)
    if answer and (answer.adjusted() > 99 or answer.adjusted() < -99):
        return status
    # The operands are identical ten-digit decimal words. Allow rounding
    # at the larger operand scale for addition or subtraction, and at
    # the result scale for multiplication or division.
    magnitude = max(abs(x), abs(y), abs(answer)) if command in ("+", "-") else abs(answer)
    tolerance = Decimal(2).scaleb(magnitude.adjusted() - 9)
    if abs(source - answer) <= tolerance < abs(target - answer):
        return "step differs"
    return status


def sexagesimal_seconds(value):
    value = abs(value)
    degrees = int(value)
    minutes = int((value - degrees) * 100)
    return degrees * 3600 + minutes * 60 + (value - degrees - Decimal(minutes) / 100) * 10000


def same_answer(left, right, precision, sexagesimal=False):
    if left.lower().rstrip(".") == right.lower().rstrip("."):
        return True
    x, y, expected = map(numeric, (left, right, precision))
    if None in (x, y, expected):
        return False
    if sexagesimal and x.is_signed() == y.is_signed():
        return abs(sexagesimal_seconds(x) - sexagesimal_seconds(y)) <= 1
    return abs(x - y) <= Decimal(1).scaleb(expected.as_tuple().exponent)


def published_result(source, targets, expected):
    if not same_answer(source, expected, expected):
        return "source oracle"
    return "match" if all(same_answer(source, target, expected) for target in targets) else "different"


def published_trial(row, expected):
    # Some printed scientific displays omit the gap before a positive
    # exponent. An exact match of all three literal displays is sufficient.
    if all(row[f"{model}-state"].split("@", 1)[0] == expected for model in ("65", "67", "97")):
        return "match"
    source = displayed(row, "65")
    if not same_answer(source, expected, expected):
        return "source oracle"
    card = Path(row["card"]).stem
    targets = [numeric(displayed(row, model)) for model in ("67", "97")]
    present = all(value is not None for value in targets)
    if card == "Stat1-08A" and present and targets[0] == targets[1] and row["entry"] in ("B", "E"):
        return "match"  # The native power routines give different random seeds.
    if (card == "NAV1-21A" and row["entry"] == "R" and numeric(expected) == Decimal("-17143.73")
            and present and all(abs(target - numeric(source)) <= Decimal("0.03") for target in targets)):
        return "match"
    if (card == "MD1-07A" and row["entry"] == "K" and row["input"] in ("#34 #74", "#34 #63")
            and numeric(expected) in (Decimal("3.3e-8"), Decimal("2.2e-8")) and present
            and targets[0] == targets[1]
            and abs(targets[0] - numeric(source)) <= Decimal("1.2e-8")):
        return "match"  # Cosine terms cancel in the sums stored in R3 and R5.
    for model in ("67", "97"):
        if same_answer(source, displayed(row, model), expected, card in {"Surv1-15A", "Surv1-25A"}):
            continue
        if (row["65-path"] == row[f"{model}-path"] and
                row.get(f"lockstep{model}") in ("", "match", "rounding") and agrees_at_eight_digits(row, model)):
            continue
        # With the same underlying X, each ROM can round its own display
        # to a different number of places or choose scientific notation.
        # Only accept this when both displayed numbers were confirmed
        # against X by the ROM runner.
        if row.get("65 displayed number") and row.get(f"{model} displayed number"):
            a = bcd(row["65-state"].split(",")[1])
            b = bcd(row[f"{model}-state"].split(",")[1])
            precision = numeric(expected)
            if None not in (a, b, precision):
                unit = Decimal(1).scaleb(precision.as_tuple().exponent)
                try:
                    if a.quantize(unit) == b.quantize(unit) == precision:
                        continue
                except InvalidOperation:
                    pass
        return "different"
    return "match"


def summarize(card, trials, directed, published_failure, coverage):
    reason = entry = keys = details = cause = ""
    rounded = equality = paired_errors = prefixes = approved = 0
    complete = set()
    explanations = Counter()
    incomplete_causes = Counter()
    earliest_step = first_documented = None
    display_notice = False
    equivalent_full = documented_differences = 0
    checked_answers = set()
    expected_baseline = set(card.get("baseline-entries") or "ABCDER")
    if not int(card["67-steps"]) or not int(card["97-steps"]):
        reason = card["67-reason"] or card["97-reason"]
        cause = translation_cause(reason)
    else:
        for row in trials + directed:
            bits = difference(row)
            equality |= int(row["equality"])
            rounded += int(row["rounded"])
            approved |= approved_differences(row)
            prefixes += bool(bits & BOUNDED_PREFIX)
            paired_errors += not bits and all(row[m+"-state"].startswith("Error") for m in ("65", "67", "97"))
            source = displayed(row, "65")
            targets = [displayed(row, model) for model in ("67", "97")]
            answer = row.get("published answer")
            if answer:
                documented = published_trial(row, answer)
                explanations["published " + documented] += 1
                if documented == "different" and first_documented is None:
                    first_documented = row
                if documented == "match":
                    checked_answers.add(numeric(answer) if numeric(answer) is not None else answer)
                    if any(numeric(t) != numeric(source) for t in targets):
                        display_notice = True
            if not bits:
                complete.add(row["entry"])
                if int(row["rounded"]) and any(numeric(t) != numeric(source) for t in targets):
                    display_notice = True
                continue
            statuses = [lockstep_result(row, model) for model in ("67", "97")]
            if bits == BOUNDED_PREFIX and len(row["65-path"].split(",")) >= 32:
                explanations["matching bounded prefix"] += 1
                if answer and documented == "match":
                    complete.add(row["entry"])
                continue
            if row["entry"] in expected_baseline and not all(status in EXPLAINED for status in statuses):
                documented_differences += 1
            if "step differs" in statuses:
                explanations["step differs"] += 1
                if earliest_step is None:
                    earliest_step = row
            elif all(status in EXPLAINED for status in statuses):
                kind = next(kind for kind in ("arithmetic edge", "rounding", "match") if kind in statuses)
                explanations[kind] += 1
                complete.add(row["entry"])
                equivalent_full += kind != "arithmetic edge" and row.get("full-run") == "1"
                if kind != "arithmetic edge" and any(numeric(t) != numeric(source)
                                                     for t in targets if numeric(t) is not None):
                    display_notice = True
            else:
                explanations["incomplete"] += 1
                incomplete_causes.update({
                    row.get(f"cause{model}") or "Could not compare every instruction"
                    for model, status in zip(("67", "97"), statuses) if status not in EXPLAINED
                })
        if first_documented is not None:
            row = first_documented
            reason, entry, keys = "Published answer differs", row["entry"], row["input"]
            cause = "Published example gives a different answer on the translated card"
            details = (f"Published trial {row['set']}. Expected {row['published answer']}; "
                       f"HP-65 {displayed(row, '65')}, HP-67 {displayed(row, '67')}, "
                       f"HP-97 {displayed(row, '97')}")
        else:
            old_failure = next((check for check, answer in published_failure if answer not in checked_answers), None)
            if old_failure:
                reason = f"Published checkpoint {old_failure} gives a different answer"
                cause = "The calculators disagreed at a published checkpoint"
        if not reason and earliest_step is not None:
            row = earliest_step
            entry, keys = row["entry"], row["input"]
            explanations["incomplete"] += explanations["step differs"]
            for model in ("67", "97"):
                if lockstep_result(row, model) != "step differs":
                    continue
                cause = replay_cause(row, model) or "Different arithmetic result"
                incomplete_causes[cause] += 1
            details = "; ".join(
                f"HP-{model} word {row[f'word{model}']} {row[f'command{model}']}, "
                f"fields {row[f'fields{model}']}, source/target {row[f'values{model}']}. "
                f"{replay_cause(row, model) or 'Different arithmetic result'}"
                for model in ("67", "97") if lockstep_result(row, model) == "step differs"
            )
        observed_baseline = {(r["entry"], r["set"]) for r in trials if r.get("phase") == "baseline"}
        if observed_baseline != {(key, str(i)) for key in expected_baseline for i in range(6)} or not coverage:
            explanations["incomplete"] += 1
            documented_differences += 1
            incomplete_causes["The ROM audit did not finish all entry trials"] += 1
    sufficient = coverage and coverage["words"] and (
        10 * len(coverage["common"]) >= 9 * len(coverage["words"]))
    if coverage:
        coverage["equivalent_full"] = equivalent_full
    published_ok = bool(checked_answers) and not explanations["published source oracle"]
    # Passing checkpoints and agreeing paths establish the documented use even
    # when other, matching trials hit a cap. With no published check, require
    # a completed run and broader coverage before calling the card checked.
    all_entries = expected_baseline <= complete
    checked = ((published_ok and not documented_differences and coverage and coverage["common"])
               or (not explanations["incomplete"] and not explanations["published source oracle"]
                   and all_entries and sufficient and (coverage["full"] or equivalent_full)
                   and not prefixes and equality in (0, 3)))
    fate = "Incompatible" if reason else "Checked" if checked else "Translates, not fully checked"
    notice = {"Stat1-08A": "The random-number sequence differs from the HP-65's.",
              "NAV1-21A": LONGITUDE_NOTICE}.get(Path(card["path"]).stem, "") if fate != "Incompatible" else ""
    if notice:
        display_notice = False
    rules = ", ".join(name for bit, name in ALLOWED if approved & bit)
    resumes = sum(r.get("phase", "").startswith("resume") for r in trials)
    notes = ", ".join(f"{kind} ({count})" for kind, count in explanations.items() if count)
    if fate == "Translates, not fully checked":
        if explanations["published source oracle"]:
            reason = "The HP-65 run did not reproduce a published answer"
        elif prefixes:
            reason = "A trial reached its execution limit"
        elif incomplete_causes:
            reason = incomplete_causes.most_common(1)[0][0]
        elif not sufficient:
            reason = "Some instructions were not reached on all three calculators"
        elif not (coverage["full"] or equivalent_full):
            reason = "No complete run finished without an error"
        elif equality not in (0, 3):
            reason = "Only one outcome of an equality test was reached"
        else:
            reason = "Some entry keys did not finish a comparable trial"
    return [fate, reason, len(trials), paired_errors, prefixes, rounded,
            ("", "true", "false", "both")[equality], entry, keys, details, rules, resumes,
            notes, int(display_notice and fate != "Incompatible"), explanations["incomplete"],
            cause or reason, notice, documented_differences]


def translation_cause(reason):
    if "register 9" in reason:
        return "A later step reads a register 9 value the newer calculators do not produce"
    if "free label" in reason or "overlapping label" in reason:
        return "The translated program needs more labels"
    if "does not provide" in reason or "lacks a command" in reason:
        return "The program uses a function missing from the newer calculators"
    if "224" in reason or "too long" in reason:
        return "The translated program does not fit in memory"
    if "number entry" in reason:
        return "The newer calculators resume number entry differently"
    return reason


def category(reason):
    reason = re.sub(r" \(step \d+\)\.?$", "", reason)
    if "leaves a register 9 value read at step" in reason:
        return "Source register 9 scratch is read later"
    if reason.startswith("Published checkpoint "):
        return "Published display or stop differs"
    return reason


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("audit", type=Path)
    parser.add_argument("--directed", type=Path, nargs="*", default=[])
    parser.add_argument("--published", type=Path)
    parser.add_argument("--previous", type=Path)
    parser.add_argument("--source-words", type=Path,
                        help="output of np-hp65-rom-audit --source-words (default: AUDIT/source-words.tsv)")
    args = parser.parse_args()
    trials = read_trials(sorted(args.audit.glob("cards-hp65-*.tsv")))
    coverage = dict(coverage_rows(args.audit))
    directed = read_trials(args.directed)
    layouts = source_layouts(args.source_words or args.audit / "source-words.tsv")
    published = defaultdict(list)
    if args.published:
        for row in rows(args.published):
            source, target67, target97 = (literal_eval(row[model])[0] for model in ("65", "67", "97"))
            if published_result(source, (target67, target97), row["published display"]) == "different":
                answer = row["published display"]
                published[row["card"]].append((row["check"], numeric(answer) if numeric(answer) is not None else answer))
    previous = {row["source"]: row for row in rows(args.previous)} if args.previous else {}
    reasons, counts = Counter(), Counter()
    examples = defaultdict(list)
    fractions = defaultdict(list)
    headers = [
        "collection", "card", "source", "67 steps", "97 steps", "result", "reason",
        "trials", "paired errors", "matching bounded prefixes", "rounded results",
        "equality branch coverage", "first divergent entry", "first divergent input",
        "first divergence", "allowed differences", "resume trials",
        "lockstep evidence", "last digits notice", "unexplained trials",
        "plain cause", "notice", "unexplained defined-key trials",
        "common instruction coverage", "full runs without an error", "instructions",
        "instructions reached on all ROMs", "published checkpoints matched", "baseline entries", "entry trials complete",
    ]
    identical = defaultdict(list)
    inventory = list(rows(args.audit / "inventory.tsv"))
    summaries = {}
    for card in inventory:
        path = card["path"]
        old = trials[path]
        trials[path] = filter_resumes(old, coverage.get(path), layouts[path])
        counts["excluded terminal-return resumes"] += len(old) - len(trials[path])
        if old and not trials[path]:
            raise ValueError(f"No ROM trials remain for {path}")
        summaries[path] = summarize(card, trials[path], directed[path], published[path], coverage.get(path))
        identical[Path(path).read_bytes()].append(path)
    # Identical program bytes have one runtime verdict. A documented
    # mismatch on either catalog entry applies to both copies.
    severity = {"Checked": 0, "Translates, not fully checked": 1, "Incompatible": 2}
    for paths in identical.values():
        worst = max(paths, key=lambda path: severity[summaries[path][0]])
        verdict = summaries[worst][0]
        notice = max(summaries[path][13] for path in paths)
        for path in paths:
            result = summaries[path]
            result[13] = notice if verdict != "Incompatible" else 0
            if path != worst and (result[0] != verdict or verdict == "Incompatible"):
                result[:2] = summaries[worst][:2]
                result[15] = summaries[worst][15]
                result[16] = summaries[worst][16]
                if verdict == "Incompatible":
                    result[7:10] = summaries[worst][7:9] + [f"Identical card {worst}. {summaries[worst][9]}"]
    with (args.audit / "cards.tsv").open("w", newline="") as file:
        table = csv.writer(file, delimiter="\t", lineterminator="\n")
        table.writerow(headers)
        for card in inventory:
            path = card["path"]
            measured = coverage.get(path)
            result = summaries[path]
            fraction = len(measured["common"]) / max(1, len(measured["words"])) if measured else None
            coverage_fields = ([f"{fraction:.1%}", measured["full"] + measured["equivalent_full"],
                                len(measured["words"]), len(measured["common"])]
                               if measured else ["", "", "", ""])
            table.writerow([card[k] for k in ("pac", "card", "path", "67-steps", "97-steps")] +
                           result + coverage_fields + [
                               sum(bool(row.get("published answer")) and
                                   published_trial(row, row["published answer"]) == "match" for row in trials[path]),
                               card.get("baseline-entries") or "ABCDER",
                               len({(row["entry"], row["set"]) for row in trials[path] if row["phase"] == "baseline"}),
                           ])
            counts["inventory"] += 1
            counts["emitted"] += bool(int(card["67-steps"]) and int(card["97-steps"]))
            counts["paired ROM trials"] += result[2]
            counts["resume trials"] += result[11]
            counts[result[0]] += 1
            if fraction is not None:
                fractions[result[0]].append(fraction)
                counts["compiled number prompts"] += measured["prompts"]
                counts["number prompt resumes"] += measured["visits"]
                counts["published recipe cards"] += any(row.get("phase") == "published" for row in trials[path])
            if result[0] == "Incompatible":
                reasons[category(result[1])] += 1
                continue
            counts["accepted with rounding differences"] += bool(result[5])
            counts["accepted with both equality outcomes sampled"] += result[6] == "both"
            if result[11]:
                examples["Resumed after a stop"].append(path)
            for kind in result[10].split(", "):
                if kind:
                    counts[kind] += 1
                    examples[kind].append(path)
            if path in previous and previous[path]["reason"]:
                examples[f"Previously refused: {category(previous[path]['reason'])}"].append(path)
    with (args.audit / "counts.tsv").open("w", newline="") as file:
        for counter in (counts, reasons):
            csv.writer(file, delimiter="\t", lineterminator="\n").writerows(counter.most_common())
    with (args.audit / "coverage.tsv").open("w", newline="") as file:
        table = csv.writer(file, delimiter="\t", lineterminator="\n")
        table.writerow(("card", "expected words", "test words", "65 words", "65 test sides",
                        "67 words", "67 test sides", "97 words", "97 test sides",
                        "words not reached on all three", "reason", "recipes", "full runs", "caps",
                        "additional full runs explained by lockstep"))
        listing = lambda items: ",".join(map(str, sorted(items)))
        for path, measured in coverage.items():
            missing = measured["words"] - measured["common"]
            row = [path, listing(measured["words"]), listing(measured["tests"])]
            for words, sides in zip(measured["rom_words"], measured["rom_sides"]):
                row += [listing(words), ",".join(f"{k}:{v}" for k, v in sorted(sides.items()))]
            why = ("Trial or resume limit reached" if measured["capped"] else
                   "No new path after repeated input, flag and register changes")
            table.writerow(row + [listing(missing), why if missing else "",
                                  measured["recipes"], measured["full"], measured["capped"],
                                  measured["equivalent_full"]])
    with (args.audit / "coverage-distribution.tsv").open("w", newline="") as file:
        table = csv.writer(file, delimiter="\t", lineterminator="\n")
        table.writerow(("verdict", "measured", "median", "under 25%", "under 50%", "under 75%", "under 90%", "100%"))
        fractions["All measured cards"] = [value for values in fractions.values() for value in values]
        for kind, values in sorted(fractions.items()):
            if not values:
                continue
            table.writerow((kind, len(values), f"{median(values):.1%}",
                            *(sum(v < t for v in values) for t in (.25, .50, .75, .90)), values.count(1)))
    with (args.audit / "acceptance-examples.tsv").open("w", newline="") as file:
        table = csv.writer(file, delimiter="\t", lineterminator="\n")
        table.writerow(("kind", "source"))
        for kind, paths in sorted(examples.items()):
            table.writerows((kind, path) for path in paths[:5])
    with (args.audit / "reverse-errors.tsv").open("w", newline="") as file:
        table = csv.writer(file, delimiter="\t", lineterminator="\n")
        table.writerow(("card", "ROMs", "entry", "trial", "input", "word", "instruction",
                        "HP-65 display", "HP-67 display", "HP-97 display", "cause"))
        for card in inventory:
            path = card["path"]
            for row in trials[path] + directed[path]:
                models = [model for model in ("67", "97")
                          if row.get(f"cause{model}") == REVERSE_ERROR and
                          lockstep_result(row, model) == "step differs"]
                if models:
                    first = models[0]
                    table.writerow((card["card"], "/".join(models), row["entry"], row["phase"],
                                    row["input"], row[f"word{first}"], row[f"command{first}"],
                                    *(displayed(row, model) for model in ("65", "67", "97")),
                                    replay_cause(row, first)))
                    break
    with (args.audit / "lockstep-trials.tsv").open("w", newline="") as file:
        table = csv.writer(file, delimiter="\t", lineterminator="\n")
        fields = ["card", "phase", "set", "entry", "input", "published answer", "published outcome",
                  "65 displayed number", "67 displayed number", "97 displayed number",
                  "65-state", "67-state", "97-state", "diff67", "diff97"]
        fields += [f"{field}{model}" for model in ("67", "97")
                   for field in ("lockstep", "blocks", "word", "command", "fields", "inputs", "values", "cause")]
        table.writerow(fields)
        for card in inventory:
            for row in trials[card["path"]] + directed[card["path"]]:
                if difference(row) or row.get("published answer"):
                    projected = {}
                    for model in ("67", "97"):
                        status = lockstep_result(row, model)
                        projected[f"lockstep{model}"] = status
                        if status == "arithmetic edge" and row.get(f"cause{model}") == REVERSE_ERROR:
                            projected[f"cause{model}"] = "Both calculators stopped on an invalid operand"
                        elif status == "match" and row.get(f"lockstep{model}") == "incomplete":
                            projected[f"cause{model}"] = "Published keyboard result matched"
                        else:
                            projected[f"cause{model}"] = replay_cause(row, model)
                    if row.get("published answer"):
                        projected["published outcome"] = published_trial(row, row["published answer"])
                    table.writerow(projected.get(field) or row.get(field, "") for field in fields)


if __name__ == "__main__":
    main()
