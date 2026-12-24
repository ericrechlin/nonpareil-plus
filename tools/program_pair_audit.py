#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measure shipped listing conversions and replay keyboard examples on the ROMs.

Build np-program-pair-audit and prepare the calculator tree with prepare_models.py.
Run this script with the executable, calculators directory and evidence directory.
Use --measure-only to produce static evidence or --replay-only to reuse it.
"""
import argparse
from collections import Counter, defaultdict
import csv
from dataclasses import dataclass
from functools import lru_cache
import gzip
from pathlib import Path
import re
import statistics
import subprocess
import tempfile
import xml.etree.ElementTree as ET

import program_library as library
from hp65_audit_report import numeric, same_answer
from program_pair_precision import precision_only

ROOT = Path(__file__).resolve().parents[1]
COUNTS = ("instructions", "labels", "flags", "registers", "tail", "unknown")
MEASURE_COLUMNS = (
    "program", "source", "target", "status", "route", "source_stored", "target_stored",
    *(f"{side}_{name}" for side in ("source", "target") for name in COUNTS),
    "message",
)
REPLAY_COLUMNS = (
    "program", "source", "target", "example", "status", "checkpoint", "inputs",
    "target_keys", "expected", "source_answer", "target_answer", "message", "precision",
)
ALIASES = {
    "25": ("25c",), "33e": ("33c",), "38e": ("38c",),
    "15c": ("15c-192",), "16c": ("16c-extended",),
}


@dataclass(frozen=True)
class Program:
    name: str
    model: str
    path: Path
    partner: Path | None = None
    examples: tuple[Path, ...] = ()

    def request(self, operation, target="-", script=None):
        parts = [operation, self.model, str(self.path), str(self.partner or ""), target]
        return parts if script is None else [*parts, str(script)]


class Driver:
    def __init__(self, binary, calculators, log):
        self.proc = subprocess.Popen(
            [binary, calculators], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=log, encoding="utf-8", errors="replace",
        )
        models = [row for row in self.receive() if row[0] == "model"]
        self.models = [row[1] for row in models]
        self.capacity = {row[1]: int(row[2]) for row in models if len(row) > 2}

    def receive(self):
        rows = []
        for line in self.proc.stdout:
            if line == "@end\n":
                return rows
            if line.startswith("@"):
                rows.append(line[1:].rstrip("\r\n").split("\t"))
        raise RuntimeError(f"ROM driver stopped unexpectedly ({self.proc.poll()})")

    def call(self, fields):
        if any("\n" in value or "\t" in value for value in fields):
            raise ValueError("ROM driver fields may not contain tabs or newlines")
        self.proc.stdin.write("\t".join(fields) + "\n")
        self.proc.stdin.flush()
        return self.receive()

    def close(self):
        self.proc.stdin.close()
        self.proc.stdout.close()
        if self.proc.wait():
            raise RuntimeError("ROM driver failed")


def script_candidates(path):
    stem = path.stem.removesuffix("-book")
    primary = [path.with_suffix(".script"), path.with_name(stem + ".script")]
    for match in sorted(path.parent.glob(stem + "*example*.script")):
        if re.match(re.escape(stem) + r"[- ._]", match.name):
            primary.append(match)
    return tuple(p for p in dict.fromkeys(primary) if p.is_file())


def inventory(assets):
    programs = []
    excluded = []
    for book in ET.parse(assets / "programs/library.xml").iter("book"):
        for entry in book.findall("program"):
            relative = entry.get("file")
            model = entry.get("model")
            fmt = entry.get("format", "listing")
            name = "library/" + relative
            if fmt != "listing":
                excluded.append((name, model, fmt, "No keystroke translation from this format"))
                continue
            base = library.UL6797 if relative.startswith("ul6797/") else next(
                p for p in (library.SOURCE, library.HPCALC, library.VOYAGER, library.NINE5, library.HP55)
                if (p / relative).is_file()
            )
            original = base / relative.removeprefix("ul6797/")
            for source_model in (model, *ALIASES.get(model, ())):
                programs.append(Program(name, source_model, assets / "programs" / relative,
                                        examples=script_candidates(original)))
    for manifest in sorted((assets / "cards").glob("*/manifest.xml")):
        original = ROOT / "pacs" / manifest.parent.name
        cards = []
        for card in ET.parse(manifest).iter("card"):
            path = manifest.parent / card.findtext("file")
            track = int(ET.parse(path).getroot()[0].text, 16) >> 24 if path.suffix == ".xml" else 0
            cards.append((card, path, track))
        named = {(c.findtext("pac"), c.findtext("name") or c.findtext("id")): (p, t)
                 for c, p, t in cards}
        consumed = set()
        for card, path, track in sorted(cards, key=lambda item: item[2]):
            name = f"cards/{manifest.parent.name}/{path.name}"
            if path in consumed:
                continue
            if track not in (0, 3, 4):
                excluded.append((name, "67/97", f"track {track}", "Data or other non-program card"))
                continue
            ident = card.findtext("id")
            display = card.findtext("name") or ident
            partner = None
            if track == 3:
                base, _, side = display.rpartition("-")
                choices = [display + "-2"]
                if side.isdigit() and int(side) % 2:
                    choices.insert(0, f"{base}-{int(side) + 1}")
                for candidate in choices:
                    other, typ = named.get((card.findtext("pac"), candidate), (None, None))
                    if typ == 4 and other not in consumed:
                        partner = other
                        consumed.add(other)
                        break
            models = ("65",) if track == 0 else ("67", "97")
            names = [path.stem, ident, display]
            if partner:
                names.append(partner.stem)
            examples = [original / (stem + ".examples") for stem in names]
            if track == 0:
                examples.extend(p for p in sorted((ROOT / "pacs").glob("verification-hp65*/*.examples"))
                                if p.stem in names or p.stem.startswith(path.stem + "-"))
            for model in models:
                programs.append(Program(name, model, path, partner,
                                        tuple(p for p in dict.fromkeys(examples) if p.is_file())))
    return programs, excluded


def writer(file, columns):
    output = csv.writer(file, delimiter="\t", lineterminator="\n")
    output.writerow(columns)
    return output


def targets(driver, model):
    result = [target for target in driver.models if target != model and
              not (model == "65" and target in ("67", "97"))]
    result.append("41cx")
    if model in ("65", "67", "97"):
        result.append("41-reader")
    if model == "65":
        result.append("41-bundled")
    return result


def measure(driver, programs, destination, bundled_only=False):
    with (destination / "listings.tsv").open("w", encoding="utf-8") as file:
        output = writer(file, MEASURE_COLUMNS)
        for index, program in enumerate(programs, 1):
            rows = driver.call(program.request("measure-bundled" if bundled_only else "measure"))
            if rows[0][0] == "source-error":
                zeroes = (0,) * (2 + 2 * len(COUNTS))
                for target in ("41-bundled",) if bundled_only else targets(driver, program.model):
                    output.writerow((program.name, program.model, target, "source-error",
                                     "", *zeroes, rows[0][1]))
            else:
                for row in rows:
                    if row[0] != "pair" or len(row) + 1 != len(MEASURE_COLUMNS):
                        raise RuntimeError(f"Unexpected driver row: {row}")
                    output.writerow((program.name, program.model, *row[1:]))
            if index % 100 == 0:
                file.flush()
                print(f"Measured {index}/{len(programs)} source programs", flush=True)


def tsv(path):
    with path.open(encoding="utf-8") as file:
        yield from csv.DictReader(file, delimiter="\t")


def growth(row):
    return 100 * (int(row["target_instructions"]) / source_instructions(row) - 1)


@lru_cache(maxsize=None)
def hp65_padding(program):
    path = ROOT / "pacs" / program.removeprefix("cards/")
    lines = [line.partition("#")[0].strip() for line in path.read_text(encoding="utf-8").splitlines()]
    words = [line for line in lines if re.match(r"^\d+:", line)]
    padding = 0
    for word in reversed(words):
        if not re.fullmatch(r"\d+:\s*35\s+01", word):
            break
        padding += 1
    return padding


def source_instructions(row):
    size = int(row["source_instructions"])
    if size and row["source"] == "65" and row["program"].startswith("cards/"):
        size -= hp65_padding(row["program"])
    return size


def summaries(destination, models):
    pairs = defaultdict(list)
    for row in tsv(destination / "listings.tsv"):
        pairs[row["source"], row["target"]].append(row)
    checks = defaultdict(dict)
    replay_path = destination / "rom.tsv"
    if replay_path.is_file():
        for row in tsv(replay_path):
            key = row["source"], row["target"]
            statuses = checks[key].setdefault((row["program"], row["example"]), set())
            statuses.add(row["status"])
    with (destination / "pairs.tsv").open("w", encoding="utf-8") as file, \
         (destination / "worst-five.tsv").open("w", encoding="utf-8") as worst_file:
        output = writer(file, (
            "source", "target", "programs", "translated", "native", "refused", "source_error",
            "median_percent", "over_10_percent", "added_labels", "added_flags", "added_register_moves",
            "added_tail", "rom_scenarios_attempted", "rom_scenarios_with_results", "differing_scenarios",
        ))
        worst = writer(worst_file, ("source", "target", "rank", "program", "before", "after", "growth_percent"))
        for source in models:
            for target in [*models, "41cx", "41-reader", "41-printer", "41-bundled"]:
                if source == target or (target == "41-reader" and source not in ("65", "67", "97")) or \
                        (target == "41-printer" and source not in ("19c", "95c", "97")) or \
                        (target == "41-bundled" and source != "65") or \
                        (source == "65" and target in ("67", "97")):
                    continue
                attempts = pairs[source, target]
                translated = [r for r in attempts if r["status"] == "translated"]
                sizes = [r for r in translated if source_instructions(r) > 0]
                added = [sum(max(0, int(r[f"target_{kind}"]) - int(r[f"source_{kind}"]))
                             for r in translated) for kind in ("labels", "flags", "registers", "tail")]
                statuses = Counter(r["status"] for r in attempts)
                scenarios = checks[source, target].values()
                output.writerow((
                    source, target, len(attempts), len(translated), statuses["native"], statuses["refused"],
                    statuses["source-error"], f"{statistics.median(map(growth, sizes)):.2f}" if sizes else "",
                    sum(int(r["target_instructions"]) * 10 > source_instructions(r) * 11 for r in sizes),
                    *added, len(scenarios), sum(bool(s & {"match", "different", "sample difference",
                                                        "source oracle", "inconclusive"}) for s in scenarios),
                    sum("different" in s for s in scenarios),
                ))
                for rank, r in enumerate(sorted(sizes, key=growth, reverse=True)[:5], 1):
                    worst.writerow((source, target, rank, r["program"], source_instructions(r),
                                    r["target_instructions"], f"{growth(r):.2f}"))


def refusal_reason(row):
    """Classify the first diagnostic. One repair can expose a later refusal."""
    text = row["message"]
    lower = text.lower()
    if row["status"] == "source-error":
        return "Input could not be decoded"
    if "audited copy" in lower or row["target"] == "41-bundled":
        return "Bundled HP-65 card verdict"
    if ("target holds" in lower or "source calculator holds" in lower or
            "not enough program memory" in lower or "free bytes" in lower):
        return "Program memory limit"
    if "install" in lower and ("printer" in lower or "prx" in lower):
        return "Requires a printer module"
    if "catalog does not name" in lower or "unrecognized" in lower or "unreadable" in lower:
        return "Keycode decoder or source metadata"
    if "entry flag" in lower or "numeric entry at start" in lower or "skips on equality" in lower:
        return "Different keyboard-entry, flag or predicate behavior"
    if "statistics" in lower and ("register" in lower or "accumulat" in lower):
        return "Statistics register layout"
    if "skip a different" in lower or "conditional skip" in lower or "inside a merged" in lower or \
            "would skip" in lower or "no local label" in lower or "no free" in lower:
        return "Control-flow rewrite required"
    if "user-mode" in lower or "multiple program slots" in lower or "insert card side" in lower:
        return "Program, USER mode or media layout"
    match = re.search(r"(?:does not provide |instructions include |translation cannot convert )"
                      r"(.+?) \(step \d+\)", text)
    if match:
        command = re.sub(r"^[fgh] ", "", match[1]).upper()
    else:
        match = re.search(r"^Step \d+ \(line \d+\), (.+?)\. ", text)
        command = match[1].upper() if match else ""
    if re.match(r"^(?:LBL|GTO|GSB|RTN|JUMP|RETURN|CALL)", command) or " GTO " in command:
        return "Branch addressing, local label or return"
    if re.match(r"^(?:FIX|SCI|ENG|DSP|DEC|BIN|HEX|OCT|WSIZE|FLOAT)", command):
        return "Display format or number representation"
    if re.match(r"^(?:CF|SF|FS\?|F\?|F\d|DSZ|ISZ|DSE|ISG)", command):
        return "Flag, loop counter or skip instruction"
    if re.match(r"^(?:RCL|STO|X<>|X≷)", command):
        return "Register operand or storage arithmetic"
    if re.match(r"^(?:PRT|PRINT|PAPER|SPACE|ADV|W/DATA|WDTA|MERGE)", command):
        return "Printer or card I/O"
    if row["source"] in ("12c", "38e", "38c") and \
            re.fullmatch(r"CL FIN|[NIP]V?|PMT|FV|BEGIN|END|INT|IRR|NPV|12[×÷*/]", command):
        return "Financial instruction"
    if re.fullmatch(r"-?\d+( +[.\w-]+)*", command):
        return "Keycode decoder or source metadata"
    if command and "?" in command:
        return "Conditional test missing from direct map"
    if command:
        return "Other instruction missing from direct map"
    return "Other refusal"


def grouped_reasons(destination):
    groups = defaultdict(list)
    for row in tsv(destination / "listings.tsv"):
        scope = row["source"], row["target"]
        if row["status"] in ("source-error", "refused"):
            groups["refusal", refusal_reason(row)].append(row)
        if row["status"] != "translated" or source_instructions(row) <= 0 or growth(row) <= 10 + 1e-9:
            continue
        found = False
        if scope == ("25", "29c") or scope == ("25c", "29c"):
            if row["route"] == "legacy" and int(row["target_stored"]) > int(row["source_stored"]):
                groups["growth", "HP-29C exit and padding"].append(row)
                found = True
        for key, reason in (("labels", "Additional labels"), ("flags", "Additional flag operations"),
                            ("registers", "Additional register operations"), ("tail", "Larger exit sequence")):
            if int(row[f"target_{key}"]) > int(row[f"source_{key}"]):
                groups["growth", reason].append(row)
                found = True
        if not found:
            groups["growth", "Other instruction expansion"].append(row)
    with (destination / "reasons.tsv").open("w", encoding="utf-8") as file:
        output = writer(file, ("kind", "reason", "attempts", "distinct_paths", "source", "target",
                               "example", "message"))
        for (kind, reason), rows in sorted(groups.items(), key=lambda item: (item[0][0], -len(item[1]), item[0][1])):
            example = min(rows, key=lambda r: (r["program"], r["source"], r["target"]))
            output.writerow((kind, reason, len(rows), len({r["program"] for r in rows}),
                             example["source"], example["target"], example["program"], example["message"]))


def dump_worst(driver, programs, destination):
    by_key = {(p.name, p.model): p for p in programs}
    with (destination / "worst-listings.tsv").open("w", encoding="utf-8") as file:
        output = writer(file, ("source", "target", "rank", "program", "side", "step", "mnemonic", "codes"))
        for row in tsv(destination / "worst-five.tsv"):
            source, target = row["source"], row["target"]
            program = by_key[row["program"], source]
            key = (source, target, row["rank"], program.name)
            for side, model in (("source", source), ("target", target)):
                for result in driver.call(program.request("dump", "-" if side == "source" else model)):
                    if result[0] == "step":
                        output.writerow((*key, side, *result[1:], *([""] if len(result) == 3 else [])))
                    else:
                        output.writerow((*key, side, "", result[-1], ""))


def replay_summaries(destination):
    path = destination / "rom.tsv"
    if not path.is_file():
        return
    scenarios = defaultdict(set)
    first_differences = {}
    checkpoints = defaultdict(Counter)
    for row in tsv(path):
        key = row["source"], row["target"], row["program"], row["example"]
        scenarios[key].add(row["status"])
        if row["checkpoint"]:
            counts = checkpoints[key[:2]]
            counts[row["status"]] += 1
            counts["precision only"] += bool(row.get("precision"))
        if row["status"] in ("different", "sample difference"):
            first_differences.setdefault(key, row)
    with (destination / "wrong-first.tsv").open("w", encoding="utf-8") as file:
        output = writer(file, REPLAY_COLUMNS)
        for key, row in sorted(first_differences.items()):
            output.writerow([row.get(col, "") for col in REPLAY_COLUMNS])
    with (destination / "rom-checkpoints.tsv").open("w", encoding="utf-8") as file:
        output = writer(file, ("source", "target", "match", "precision only", "different", "sample difference"))
        for pair, counts in sorted(checkpoints.items()):
            output.writerow((*pair, *(counts[k] for k in ("match", "precision only", "different", "sample difference"))))
    by_pair = defaultdict(Counter)
    observed = {"match", "different", "sample difference", "source oracle", "inconclusive"}
    for (source, target, _, example), statuses in scenarios.items():
        kind = "sample" if example == "sample" else "published"
        group = by_pair[source, target, kind]
        group["planned"] += 1
        group["observed"] += bool(observed & statuses)
        group["matched_all"] += statuses == {"match"}
        group["difference"] += bool({"different", "sample difference"} & statuses)
        for status in statuses - {"match", "sample difference", "different"}:
            group[status] += 1
    fields = ("planned", "observed", "matched_all", "difference", "unmapped", "unmapped suffix",
              "source run failed", "target run failed", "source oracle", "inconclusive", "incomplete")
    with (destination / "rom-coverage.tsv").open("w", encoding="utf-8") as file:
        output = writer(file, ("source", "target", "kind", *fields))
        for key, results in sorted(by_pair.items()):
            output.writerow((*key, *(results[k] for k in fields)))


KEY_ALIASES = {
    "ENTER": "ENTER↑", "ENTER^": "ENTER↑", "SAVE": "SAVE↑", "X<>Y": "x≷y",
    "RDN": "R↓", "R!": "R↓", "RUP": "R↑", "SQRT": "√x", "Y^X": "yˣ",
    "X^Y": "xʸ", "E^X": "eˣ", "10^X": "10ˣ", "X^2": "x²", "*": "×",
    "/": "÷", "-": "−", "S+": "Σ+", "SIGMA+": "Σ+", "<-": "←", "BKSP": "←",
    "PI": "π", "RS": "R/S",
}
NUMBER = re.compile(r"-?(?:\d+(?:\.\d*)?|\.\d+)$")
CHECK = re.compile(r"^(?:PASS|FAIL) line (\d+): (.*) \((shown|printed) (.*)\)$")
CARD_SOURCE = {
    "67": {"DEG": "#35 #41", "RAD": "#35 #42", "GRAD": "#35 #43",
           "RTN": "#35 #22", "GSB": "#31 #22", "WRITE": "#31 #41"},
    "97": {"DEG": "#16 #-21", "RAD": "#16 #-22", "GRAD": "#16 #-23",
           "RTN": "#24", "GSB": "#23", "WRITE": "#16 #-61"},
}
CARD_KEYS = {"ADD": "+", "DIV": "/", "MUL": "*", "XY": "X<>Y", "RS": "R/S"}
TOP_KEYS = {
    "25": (14, 32), "25c": (14, 32), "29c": (13, 73, 72, 72),
    "19c": (14, 63, 62, 62), "33e": (14, 32), "33c": (14, 32),
    "34c": (25, 12), "67": (35, 22), "97": (24,), "95c": (63, 66, 31),
}
ABSOLUTE = {"25", "25c", "33e", "33c", "38e", "38c", "55", "10c", "12c"}


class Keyboard:
    def __init__(self, driver, model):
        self.model = model
        self.keys = {}
        self.labels = {}
        self.digits = {}
        self.names = defaultdict(list)
        self.encodings = {}
        rows = driver.call(("catalog", model))
        for row in rows:
            if row[0] != "key":
                continue
            code, legend, label, _ = row[1:]
            self.keys[legend.upper()] = int(code)
            if label:
                self.labels[label] = int(code)
            if legend in "0123456789.":
                self.digits[legend] = int(code)
        for row in rows:
            if row[0] != "cmd":
                continue
            _, name, encoding = row
            tokens = encoding.replace("|", "").split()
            try:
                if re.fullmatch(r"G(?:TO|SB)@\d+", name):
                    address = f"{int(name[4:]):02}"
                    prefix = [self.keys["GTO"]] if model == "55" else [
                        code for token in tokens[:-1] for code in self.stored_code(token)
                    ]
                    codes = (*prefix, *(self.digits[digit] for digit in address))
                else:
                    codes = tuple(code for token in tokens for code in self.stored_code(token))
            except (ValueError, KeyError):
                continue
            if not codes:
                continue
            self.encodings.setdefault(name, codes)
            self.names[codes].append(name)
        # f PRGM resets the HP-25/33E listing pointer from the keyboard.
        if model in TOP_KEYS:
            self.names[TOP_KEYS[model]] = ["@TOP"]
        elif model in ("10c", "12c", "38e", "38c", "55") and "GTO@0" in self.encodings:
            self.names[self.encodings["GTO@0"]] = ["@TOP"]
        elif model in ("11c", "15c", "15c-192", "16c", "16c-extended"):
            second = self.keys["CHS"] if model.startswith("15c") else self.digits["."]
            self.names[(self.keys["GTO"], second, *(self.digits["0"],) * 3)] = ["@TOP"]
        if model in ("67", "97"):
            shift = 31 if model == "67" else 16
            for label, code in self.labels.items():
                self.names[(shift, code)] = ["CALL:" + label.lower()]
        if model in ("11c", "15c", "15c-192"):
            self.names[(42, 45)] = ["@USER"]
        if model == "12c":
            self.names[(42, 35)] = ["CLREG"]
            self.encodings["CLREG"] = (42, 35)
        self.width = max(map(len, self.names), default=1)

    def stored_code(self, token):
        if token in (".", *"0123456789"):
            return [self.digits[token]]
        if token.startswith("."):
            return [self.digits[c] for c in token]
        if token.isdigit() and int(token) < 10:
            return [self.digits[str(int(token))]]
        if token in "ABCDEFabcdef":
            if self.model.startswith("16c"):
                return [self.keys[token.upper()]]
            return [self.labels[token.upper()]]
        return [int(token)]

    def key(self, token):
        if token.startswith("#"):
            return [int(token[1:])]
        if NUMBER.fullmatch(token):
            result = [self.digits[c] for c in token.lstrip("-")]
            return result + ([self.keys["CHS"]] if token.startswith("-") else [])
        if token.upper() in self.keys:
            return [self.keys[token.upper()]]
        legend = KEY_ALIASES.get(token.upper(), token).upper()
        if legend in self.keys:
            return [self.keys[legend]]
        return [self.labels[token.upper()]]

    def decode(self, text, with_positions=False):
        letters = {}
        sequence = []
        try:
            for token in text.split():
                if (self.model in ("11c", "15c", "15c-192") and token in ("A", "B", "C", "D", "E")):
                    letters[len(sequence)] = token
                sequence.extend(self.key(token))
        except (KeyError, ValueError) as exc:
            raise Unmapped(f"keyboard token {exc}") from exc
        codes = tuple(sequence)
        at = 0
        commands = []
        # Prefer the longest catalogued complete keystroke group. Absolute
        # addresses are recognized, but foreign entry positions need a map.
        while at < len(codes):
            candidates = next(((n, self.names[codes[at:at + n]])
                               for n in range(min(self.width, len(codes) - at), 0, -1)
                               if codes[at:at + n] in self.names), None)
            label = next((key for key, code in self.labels.items() if code == codes[at]), "")
            direct_labels = self.model in ("65", "67", "97", "95c")
            direct = label if direct_labels else letters.get(at, "")
            if direct and (candidates is None or candidates[0] == 1):
                command = "CALL:" + direct
                commands.append((command, at + 1) if with_positions else command)
                at += 1
                continue
            if candidates is None:
                raise Unmapped(f"unknown run-mode key group {codes[at:at + self.width]}")
            n, names = candidates
            if n == 1 and codes[at] in self.digits.values():
                name = next(digit for digit, code in self.digits.items() if code == codes[at])
            else:
                name = names[0]
            commands.append((name, at + n) if with_positions else name)
            at += n
        return commands


class Unmapped(ValueError):
    pass


def raw_keys(codes):
    return " ".join(f"#{n}" for n in codes)


class TargetKeyboard:
    def __init__(self, keyboard, target, corresponding_steps, implicit_entries=(), lower_labels=(),
                 slot_entries=(), register_map=(), step_entries=None):
        self.keyboard = keyboard
        self.reader = target in ("41-reader", "41-bundled")
        self.hp41 = target.startswith("41")
        self.corresponding_steps = corresponding_steps
        self.step_entries = step_entries or {}
        self.started = False
        self.user_mode = False
        self.implicit_entries = implicit_entries
        self.lower_labels = lower_labels
        self.slot_entries = slot_entries
        self.register_map = register_map
        self.slot_entry = False
        self.source_entry_step = None

    def label_entry(self, source_label, run):
        destination = self.step_entries["label:" + source_label]
        if isinstance(destination, tuple):
            # The labels are ordered. The ROM fetches the first body word
            # after the selected label, or the label itself on some models.
            matches = [address for label, body, address in destination
                       if self.source_entry_step in (label, body)]
            if not matches:
                raise Unmapped(f"source ROM did not identify repeated entry {source_label}")
            destination = matches[0]
        self.slot_entry = False
        if run and self.keyboard.model == "95c":
            return ("keys", raw_keys(self.keyboard.encodings["GSB" + destination]))
        prefix = "GTO@" if self.keyboard.model in ABSOLUTE else "GTO"
        codes = self.keyboard.encodings.get(prefix + destination)
        if not codes:
            raise Unmapped(f"translated keyboard entry {source_label} needs {prefix}{destination}")
        if run and self.keyboard.model == "34c":
            return ("seek-run", raw_keys(codes))
        if run:
            codes = (*codes, *self.keyboard.encodings["R/S"])
        return ("keys", raw_keys(codes))

    def command(self, name):
        keyboard = self.keyboard
        if name[:3] in ("RCL", "STO") and name[3:] in self.register_map:
            operand = self.register_map[name[3:]]
            if operand.startswith("S"):
                switch = keyboard.encodings["P<>S"]
                access = keyboard.encodings[name[:3] + operand[1:]]
                return ("keys", raw_keys((*switch, *access, *switch)))
            name = name[:3] + operand
        flag = re.fullmatch(r"([SC])F([0-3])", name)
        if flag and (operand := self.register_map.get("flag:" + flag[2])):
            scratch = self.register_map["flag-scratch"]
            commands = ["STO" + scratch, "CLX"]
            if flag[1] == "S":
                commands.append("1")
            commands.extend(("STO" + operand, "CLX", "RCL" + scratch))
            if not all(command in keyboard.encodings for command in commands):
                raise Unmapped(f"{name} needs access to translated flag register R{operand}")
            return ("keys", raw_keys(code for command in commands for code in keyboard.encodings[command]))
        if name == "CLREG" and keyboard.model in ("67", "97") and any(
                operand.startswith("S") for operand in self.register_map.values()):
            clear = keyboard.encodings["CLREG"]
            switch = keyboard.encodings["P<>S"]
            return ("keys", raw_keys((*clear, *switch, *clear, *switch)))
        if name == "@USER":
            if keyboard.model in ("11c", "15c", "15c-192"):
                self.user_mode = not self.user_mode
                return ("keys", "#42 #45")
            return ("keyboard-only", "")
        if name == "@TOP":
            self.started = False
            if self.hp41:
                return ("position", "")
            if keyboard.model == "95c":
                self.slot_entry = True
                return ("keyboard-only", "")
            for codes, names in keyboard.names.items():
                if "@TOP" in names:
                    return ("keys", raw_keys(codes))
            # A freshly loaded relative/label program is already at step 0.
            # A later reset needs an explicit target sequence.
            return ("top", "")
        if name == "GTO@0":
            return self.command("@TOP")
        if re.fullmatch(r"G(?:TO|SB)@\d+", name):
            label = self.step_entries.get(str(int(name[4:])))
            if label:
                codes = keyboard.encodings["GTO" + label]
                if name.startswith("GSB"):
                    codes = (*codes, *keyboard.encodings["R/S"])
                return ("keys", raw_keys(codes))
            if self.corresponding_steps and name in keyboard.encodings:
                return ("keys", raw_keys(keyboard.encodings[name]))
            raise Unmapped("absolute entry address needs a source-to-target line map")
        if name.startswith("CALL:"):
            letter = name[-1]
            if "label:" + letter in self.step_entries:
                return self.label_entry(letter, True)
            if letter.upper() in self.slot_entries:
                return ("keys", raw_keys(keyboard.encodings["GSB" + self.slot_entries[letter.upper()]]))
            if letter in self.implicit_entries:
                if self.hp41:
                    self.started = True
                    return ("xeq", "AUDITAA")
                if keyboard.model == "95c":
                    return ("keys", raw_keys([keyboard.labels["A"]]))
                for codes, names in keyboard.names.items():
                    if "@TOP" in names:
                        return ("keys", raw_keys((*codes, *keyboard.encodings["R/S"])))
                raise Unmapped("implicit source entry needs a target step-zero sequence")
            if self.hp41:
                self.started = True
                if self.reader:
                    return ("user-local", self.lower_labels.get(letter, letter))
                return ("local", str(10 + ord(letter.upper()) - ord("A") + 5 * letter.islower()))
            if keyboard.model in ("65", "67", "97", "95c") and letter.upper() in keyboard.labels:
                prefix = {"67": [31], "97": [16]}.get(keyboard.model, []) if letter.islower() else []
                return ("keys", raw_keys([*prefix, keyboard.labels[letter.upper()]]))
            if self.user_mode and letter in keyboard.labels:
                return ("keys", raw_keys([keyboard.labels[letter]]))
            name = "GSB" + letter
        if name[:3] in ("GTO", "GSB") and "label:" + name[3:] in self.step_entries:
            return self.label_entry(name[3:], name.startswith("GSB"))
        if name == "R/S" and self.slot_entry:
            self.slot_entry = False
            return ("keys", raw_keys([keyboard.labels["A"]]))
        if self.hp41:
            if name == "R/S" and not self.started:
                self.started = True
                return ("xeq", "AUDITAA")
            if name.startswith("GSB") and re.fullmatch(r"\d\d?", name[3:]):
                self.started = True
                original = f"{int(name[3:]):02}"
                return ("local", self.step_entries.get("local:" + original, original))
            direct = {
                "ENTER": "ENTER", "CHS": "CHS", "EEX": "EEX", ".": ".",
                "+": "+", "-": "-", "*": "*", "/": "/", "X<>Y": "X<>Y",
                "RDOWN": "RDN", "CLX": "BKSP", "SQRT": "SQRT",
                "SIN": "SIN", "COS": "COS", "TAN": "TAN", "LOG": "LOG",
                "LN": "LN", "SIGMA+": "S+", "INV": "1/x", "R/S": "R/S",
            }
            if name in direct:
                return ("keys", direct[name])
            if len(name) == 1 and name.isdigit():
                return ("keys", name)
            match = re.fullmatch(r"(STO|RCL)([0-9A-E]|\.[0-9])", name)
            if match:
                op, operand = match.groups()
                if operand[0] == ".":
                    register = 10 + int(operand[1]) if self.reader else 20 + int(operand[1])
                elif operand.isalpha():
                    register = (20 if self.reader else 30) + ord(operand) - ord("A")
                else:
                    register = int(operand)
                return ("keys", f"{op} {register:02}")
            if self.reader and name in ("STO(I)", "RCL(I)"):
                return ("keys", f"{name[:3]} shift 25")
            match = re.fullmatch(r"(FIX|SCI|ENG|SF|CF)([0-9])", name)
            if match:
                op, operand = match.groups()
                return ("function", f"{op}:{int(operand):02}" if op in ("SF", "CF") else f"{op}:{operand}")
            if name in ("DEG", "RAD", "GRD", "CLREG", "CLSIGMA", "LASTX", "RTN"):
                if name == "RTN":
                    return ("position", "")
                return ("xeq", {"GRD": "GRAD", "CLREG": "CLRG", "CLSIGMA": "CLSIG"}.get(name, name))
            raise Unmapped(f"{name} needs HP-41 keyboard adaptation")
        if name not in keyboard.encodings:
            raise Unmapped(f"{name} has no mapped target keystrokes")
        return ("keys", raw_keys(keyboard.encodings[name]))


def script_line(action, text, expected):
    check = f" => {expected}" if expected else ""
    return f"{action}: {text}{check}"


def example_script(path, program, keyboard, pace_classic_calls=False):
    """Convert a card recipe to the source ROM's normal test-script syntax."""
    if path.suffix == ".script":
        return path.read_text(encoding="utf-8")
    model = program.model
    lines = []
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.partition("#")[0].strip() if not raw.startswith("keys ") else raw.strip()
        if not line:
            continue
        action, _, arg = line.partition(" ")
        if action == "expect":
            if not lines or lines[-1].startswith("wait:") or "=>" in lines[-1]:
                lines.append("keys:")
            lines[-1] += f" => {arg}"
        elif action == "input":
            # The card harness types raw keypad characters, including EEX.
            m = re.fullmatch(r"(-?\d*\.?\d+)[eE]([+-]?\d+)", arg)
            if m:
                lines.append(f"keys: {m[1]} EEX {m[2].lstrip('+')}")
            else:
                lines.append(f"keys: {arg}")
        elif action == "keys":
            pending = []
            operand = False
            for token in arg.split():
                code = int(token.lstrip("#"))
                pending.append(f"#{code}")
                if pace_classic_calls and not operand and (11 <= code <= 15 or code == 84):
                    lines.extend(("keys: " + " ".join(pending), "wait: 57.143"))
                    pending.clear()
                operand = not operand and code in (21, 22, 23, 31, 32, 33, 34, 35)
            if pending:
                lines.append("keys: " + " ".join(pending))
        elif action == "press":
            codes = arg.split("/")
            lines.append("keys: " + " ".join("#" + n for n in codes[model == "97"].split(",")))
        elif action == "key":
            if arg in ("a", "b", "c", "d", "e"):
                keys = "f " + arg.upper()
            else:
                keys = CARD_SOURCE.get(model, {}).get(arg, CARD_KEYS.get(arg, arg))
            lines.append(f"keys: {keys}")
            if re.fullmatch(r"[A-Ea-e]|RS", arg):
                lines.append("wait: 60.55")
        elif action in ("store", "recall", "fix", "sci", "eng", "clearflag", "setflag"):
            op = {"store": "STO", "recall": "RCL", "clearflag": "CF", "setflag": "SF"}.get(action, action.upper())
            command = op + arg
            if command not in keyboard.encodings:
                if arg == "I" and model in ("67", "97"):
                    command = op + "(I)"
                if command not in keyboard.encodings:
                    raise Unmapped(f"source card action {line}")
            lines.append("keys: " + raw_keys(keyboard.encodings[command]))
        elif action == "wait":
            # Card recipes express time in ROM instruction cycles, unlike scripts.
            # Their waits are additional time, with a ceiling of 50M cycles.
            seconds = int(arg) * 56 / (196000 if model == "65" else 185000)
            while seconds > 600:
                lines.append("wait: 600")
                seconds -= 600
            lines.append(f"wait: {seconds:.3f}")
        elif action == "script":
            sibling = path.with_name(f"{arg}.{model}.script")
            if not sibling.is_file():
                raise Unmapped(f"missing nested script {sibling.name}")
            lines.extend(sibling.read_text(encoding="utf-8").splitlines())
        elif action == "card" and Path(arg).name in (program.path.name, program.path.stem) and not lines:
            continue
        else:
            lines.append(f"audit-stop: card recipe requires {action}: {arg}")
            break
    return "\n".join(lines)


def adapt_script(script, source, target, keyboards, corresponding_steps=False,
                 implicit_entries=(), lower_labels=None, slot_entries=None, register_map=None,
                 step_entries=None, source_entries=None):
    start = keyboards[source]
    end = TargetKeyboard(keyboards["41cx" if target.startswith("41") else target],
                         target, corresponding_steps, implicit_entries, lower_labels or {},
                         slot_entries or {}, register_map or {}, step_entries)
    same = source == target or target in ALIASES.get(source, ()) or source in ALIASES.get(target, ())
    call_wait = 0
    minimum_wait = 0
    checkpoint_wait = 0
    if ((source in ("19c", "29c", "67", "97") and target.startswith(("11c", "15c", "16c"))) or
            (source in ("19c", "29c") and target == "34c") or
            (source == "11c" and target.startswith("15c")) or
            (source in ("25", "25c") and target == "55")):
        # The waits in these examples let a routine reach its next stop.
        # Translated calls can take more emulated seconds on the target.
        minimum_wait = 15
        call_wait = minimum_wait
        if source in ("67", "97") or target == "34c":
            checkpoint_wait = 30
        if target == "34c":
            call_wait = minimum_wait = checkpoint_wait
    elif source in ("67", "97") and target in (
            "19c", "29c", "25", "25c", "33e", "33c", "67", "97") and not same:
        # A translated print or display can pause before the actual input
        # stop. A key sent during the pause can continue the program instead
        # of starting the next number.
        call_wait = minimum_wait = checkpoint_wait = 30
    elif target == "41-reader" and source in ("67", "97"):
        # The 82104A compatibility routines wait for printer operations
        # and PAUSE. Let the routine stop before sampling its result.
        call_wait = minimum_wait = checkpoint_wait = 30
    elif source in ("67", "97") and target in ("34c", "95c", "12c", "38c", "38e"):
        # Topcat letter keys start separate runs. These targets need time
        # to finish before more keys arrive or the replay reads the display.
        call_wait = minimum_wait = checkpoint_wait = 30
    elif target == "65" and not same:
        call_wait = checkpoint_wait = 6
    elif source == "95c" and target in ("11c", "15c", "15c-192", "34c"):
        # A slot call can finish later than the next digit in a batch.
        call_wait = minimum_wait = checkpoint_wait = 15
    elif (source in ("11c", "15c", "15c-192", "16c", "16c-extended") and target in ABSOLUTE
          and any(key.startswith("label:") for key in end.step_entries)):
        # A source letter becomes GTO followed by R/S. The target may
        # still be running when the next input starts on the same line.
        call_wait = checkpoint_wait = 5
    elif source == "95c" and target in ("19c", "29c"):
        call_wait = 1
    elif source in ("19c", "29c") and target == "95c":
        call_wait = minimum_wait = checkpoint_wait = 60
    output = []
    if target.startswith("16c") and not source.startswith("16c"):
        output.append("keys: " + raw_keys(end.keyboard.encodings["FLOAT4"]))
    checkpoints = []
    recent = []
    positioned = False
    user_mode = False
    truncated = ""
    physical_keys = 0
    fresh_registers = True
    lines = [re.split(r"\s+#(?!-?\d)", raw.strip(), maxsplit=1) for raw in script.splitlines()]
    lines = [parts for parts in lines if parts[0] and
             not parts[0].startswith(("#", "model:", "title:", "source:"))]
    for line_index, (line, *comments) in enumerate(lines):
        action, _, body = line.partition(":")
        keys, arrow, expected = body.strip().partition("=>")
        keys, expected = keys.strip(), expected.strip()
        if action == "print":
            expected, arrow = keys, "=>"
        if action == "audit-stop":
            truncated = body.strip()
            break
        if source == "97" and target in ("12c", "38c", "38e"):
            if action == "switch" and keys == "1 0":
                continue
            printed = re.fullmatch(r"(.+?)\s+\*\*\*", keys) if action == "print" else None
            checked = (line_index and lines[line_index - 1][0].startswith("keys:")
                       and "=>" in lines[line_index - 1][0])
            if printed and checked and checkpoints:
                value = numeric(printed[1])
                if value is not None and value == numeric(checkpoints[-1][2]):
                    # Preserve the checkpoint ordinal even though the
                    # target can only show the value on its display.
                    action, keys, expected, arrow = "keys", "", printed[1].strip(), "=>"
                    line = script_line(action, keys, expected)
        if action in ("switch", "stop", "print", "xeq", "alpha") and not same and \
                not (action == "print" and target == "41-printer"):
            truncated = f"{action}: needs a model-specific replay"
            break
        if source == "97" and target == "41-printer" and action == "keys" and line_index and \
                lines[line_index - 1][0].startswith("print:"):
            # The tape line can arrive before the HP-41 finishes returning
            # from the print routine. Wait before typing the next number.
            output.append("wait: 3")
        if action == "wait" and minimum_wait and 0 < float(keys) < minimum_wait:
            output.append(f"wait: {minimum_wait}")
        elif action != "keys" or same:
            output.append(line)
        else:
            try:
                pending = []
                settling = False
                if source_entries is None:
                    commands = start.decode(keys)
                    positions = ()
                else:
                    commands, positions = zip(*start.decode(keys, with_positions=True)) if keys else ((), ())
                next_keys = line_index + 1 < len(lines) and lines[line_index + 1][0].startswith("keys:")
                successive_resumes = end.hp41 and commands.count("R/S") > 1
                if source == "12c" and target in ("25", "25c", "33e", "33c", "11c", "15c", "65",
                                                   "15c-192", "19c", "29c", "67", "97", "95c", "41cx"):
                    # The HP-12C CLEAR REG also zeros the stack and LAST X.
                    commands = [key for command in commands for key in
                                (("CLREG", "CLX", "ENTER", "ENTER", "ENTER", "-")
                                 if command == "CLREG" else (command,))]
                if source == "12c" and target in ("19c", "29c", "34c", "95c"):
                    # CLEAR Sigma on the HP-12C also zeros all four stack
                    # levels and preserves LAST X. These targets clear
                    # only the accumulators.
                    commands = [key for command in commands for key in
                                (("CLSIGMA", "CLX", "ENTER", "ENTER", "ENTER")
                                 if command == "CLSIGMA" else (command,))]
                for index, command in enumerate(commands):
                    if (fresh_registers and command == "CLREG" and source in ("67", "97")
                            and target in ("38c", "38e") and command not in end.keyboard.encodings):
                        # These ROMs are cold for each replay and have no
                        # equivalent key. The source has entered no data yet.
                        continue
                    if command not in ("RTN", "@TOP", "GTO@0"):
                        fresh_registers = False
                    if positions:
                        end.source_entry_step = source_entries.get(physical_keys + positions[index])
                    runs_program = command.startswith(("CALL:", "GSB")) or command == "R/S"
                    more_keys = index + 1 < len(commands) or (not arrow and next_keys)
                    settling = bool(checkpoint_wait and runs_program and arrow and index + 1 == len(commands))
                    if (end.hp41 and command in ("MEAN", "STDDEV") and arrow and
                            line_index + 1 == len(lines) and index + 1 == len(commands)):
                        # A terminal display check observes X only. The
                        # HP-41 keyboard operation leaves a different stack.
                        kind, value = "xeq", {"MEAN": "MEAN", "STDDEV": "SDEV"}[command]
                    else:
                        kind, value = end.command(command)
                    if kind == "seek-run":
                        # Give the target time to finish the label search
                        # before sending the key that starts the program.
                        pending.append(value)
                        output.extend((script_line("keys", " ".join(pending), ""), "wait: 2"))
                        pending.clear()
                        kind, value = "keys", raw_keys(end.keyboard.encodings["R/S"])
                    if kind == "keys":
                        # The ROM script reader accepts 255 bytes of keys per line.
                        # Keep whole keyboard commands together when splitting.
                        repeated_roll = (target == "41-reader" and command in ("RDOWN", "RUP") and
                                         index > 0 and commands[index - 1] == command)
                        if len(" ".join((*pending, value))) > 255 or (repeated_roll and pending):
                            # The reader replay can miss a second roll in one
                            # burst. Give the first roll a complete key line.
                            output.append(script_line("keys", " ".join(pending), ""))
                            pending.clear()
                        pending.append(value)
                        if ((target.startswith(("11c", "15c")) or target in ("34c", "65")) and
                                command in ("SIN", "COS", "TAN", "LN", "LOG") and more_keys):
                            # A following keystroke can land while the
                            # calculator is still computing the result.
                            output.extend((script_line("keys", " ".join(pending), ""), "wait: 1"))
                            pending.clear()
                        # The books can place several calls on one line.
                        # The running target can drop subsequent keystrokes.
                        if call_wait and runs_program and more_keys:
                            output.extend((script_line("keys", " ".join(pending), ""), f"wait: {call_wait}"))
                            pending.clear()
                        elif successive_resumes and command == "R/S" and more_keys:
                            # An unchecked HP-41 key line waits for the CPU
                            # to go idle before the next group of keys.
                            output.append(script_line("keys", " ".join(pending), ""))
                            pending.clear()
                        continue
                    if pending:
                        output.append(script_line("keys", " ".join(pending), ""))
                        pending.clear()
                    if kind == "top":
                        if positioned:
                            raise Unmapped("repeated move to step 0 needs target keystrokes")
                    elif kind == "position":
                        output.extend(("keys: #31 #34", "alpha: AUDITAA"))
                    elif kind == "local":
                        if not positioned:
                            output.extend(("keys: #31 #34", "alpha: AUDITAA"))
                        output.append("keys: XEQ " + value)
                        # Local labels are searched from the current program
                        # position, including repeated labels on HP-65 cards.
                        positioned = True
                    elif kind == "user-local":
                        if not user_mode:
                            output.extend(("keys: #31 #34", "alpha: AUDITAA", "keys: USER"))
                            user_mode = True
                        letter = value.upper()
                        code = 11 + ord(letter) - ord("A") if letter <= "E" else 21 + ord(letter) - ord("F")
                        shift = "#31 " if value.islower() else ""
                        output.append(f"keys: {shift}#{code}")
                    elif kind == "function":
                        function, operand = value.split(":")
                        output.extend((f"xeq: {function}", f"keys: {operand}"))
                    elif kind == "xeq":
                        output.append(f"xeq: {value}")
                    if checkpoint_wait and runs_program and more_keys:
                        output.append(f"wait: {call_wait}")
                if settling:
                    if pending:
                        output.append(script_line("keys", " ".join(pending), ""))
                        pending.clear()
                    output.append(f"wait: {checkpoint_wait}")
                # A worked example can record the extra resumes needed
                # before a display-only check on a model without a pause.
                manual_resume = re.fullmatch(r"display resumes (\S+) (\d+)", comments[0].strip()) if comments else None
                if arrow and not keys and manual_resume and target == manual_resume[1]:
                    resume = raw_keys(end.keyboard.encodings["R/S"])
                    for _ in range(int(manual_resume[2])):
                        output.extend((script_line("keys", resume, ""), "wait: 1"))
                if pending:
                    output.append(script_line("keys", " ".join(pending), expected))
                elif arrow:
                    output.append(script_line("keys", "", expected))
                if positions:
                    physical_keys += positions[-1]
            except Unmapped as exc:
                truncated = f"{keys}: {exc}"
                break
        recent.append(line.split("=>", 1)[0].rstrip())
        if arrow:
            checkpoints.append((len(output), " / ".join(recent), expected))
        positioned = positioned or (action == "keys" and ("R/S" in keys or arrow))
    if not checkpoints:
        raise Unmapped(truncated or "example has no display or printer checkpoints")
    if truncated:
        output = output[:checkpoints[-1][0]]
    return "\n".join(output) + "\n", checkpoints, truncated


def collect(driver, program, target, script, scratch):
    scratch.write_text(script, encoding="utf-8")
    observed = {}
    rows = driver.call(program.request("run", target, scratch))
    header = rows[0]
    for row in rows[1:]:
        if row[0] == "check" and (match := CHECK.fullmatch(row[1])):
            observed[int(match[1])] = match[4]
    message = header[-1] if header[0] != "run" or header[1] not in ("0", "7") else ""
    return observed, message


def compare(source, target, expected, synthetic):
    if synthetic:
        if numeric(source) is None or numeric(target) is None:
            return "inconclusive"
        precision = max((source, target), key=lambda item: numeric(item).as_tuple().exponent)
        return "match" if same_answer(source, target, precision) else "sample difference"
    # Card scenarios store the compact LED text, including the exponent,
    # whereas the script runner preserves a gap before a positive exponent.
    if (re.search(r"\d\s+[+\-]?\d{2,3}$", source)
            and re.sub(r"\s+", "", source) == expected):
        expected = source
    if expected.casefold() == "error":
        source = "Error" if re.fullmatch(r"error[ .]*", source, re.I) else source
        target = "Error" if re.fullmatch(r"error[ .]*", target, re.I) else target
    # The HP-41 shows a cursor after a pending exponent. Compare its
    # numeric value without committing the entry on the actual keyboard.
    entry = re.fullmatch(r"([+-]?\d+(?:\.\d*)?)\s+([+-]\d{1,2})_", target)
    if entry:
        target = f"{entry[1]}E{entry[2]}"
    if not same_answer(source, expected, expected):
        return "source oracle"
    if target == "" or target.lower().startswith(("running", "busy")):
        return "inconclusive"
    return "match" if same_answer(source, target, expected) else "different"


def printer_checkpoint(text, source_model):
    # The HP-97 can print a program value without appending ***.
    return text.endswith("***") or (source_model == "97" and numeric(text) is not None)


def compare_checkpoint(program, source_model, target_model, checkpoint, source, target, expected, synthetic):
    if (source_model == "65" and source == expected and
            re.fullmatch(r"[+-]?\d+\.\d+\s+[+-]?\d{2}", target) and
            re.sub(r"\s+", "", target) == source):
        return "match", "identical displayed digits with a separate exponent field"
    if re.fullmatch(r"error[ .]*", expected, re.I) and re.fullmatch(r"error[ .]*", source, re.I):
        math_error = ((target_model in ("34c", "11c", "15c", "15c-192") and target == "Error 0") or
                      (target_model == "95c" and target == "5EE 5") or
                      (target_model.startswith("41") and target == "DATA ERROR"))
        if math_error:
            return "match", ""
    if source_model in ("95c", "97") and target_model == "41-printer" and (
            expected.endswith("***") or (source_model == "97" and target.endswith("***"))):
        source, target, expected = (text.removesuffix("***").strip() for text in (source, target, expected))
        if source_model == "97":
            # The 82143A uses # as a digit-group separator.
            target = re.sub(r"(?<=\d)#(?=\d{3}(?:\D|$))", "", target)
    status = compare(source, target, expected, synthetic)
    if status == "different":
        reason = precision_only(source_model, target_model, program, checkpoint, source, target, expected)
        if reason:
            return "match", reason
    return status, ""


def replay_context(driver, program, target):
    """Recover implicit keyboard entries from the actual stored listings."""
    labels = set()
    staged = False
    if target.startswith("41"):
        translated = driver.call(program.request("dump", target))
        staged = any(row[0] == "staged" for row in translated)
        labels = {row[2][4:] for row in translated
                  if row[0] == "step" and row[2].startswith("LBL ")}
    implicit = set()
    slot_entries = {}
    step_entries = {}
    register_map = {}
    if not target.startswith("41") and target != program.model:
        translated = driver.call(program.request("dump", target))
        register_map = {row[1]: row[2] for row in translated if row[0] == "register-map"}
        register_map.update(("flag:" + row[1], row[2]) for row in translated if row[0] == "flag-map")
        register_map.update(("flag-scratch", row[1]) for row in translated if row[0] == "flag-scratch")
        step_entries = {row[1]: row[2] for row in translated if row[0] == "step-entry"}
        mapped = defaultdict(list)
        for row in translated:
            if row[0] == "label-entry":
                mapped[row[1]].append(row[2])
        step_entries.update(("label:" + name, addresses[-1]) for name, addresses in mapped.items())
        repeated = {name for name, addresses in mapped.items() if len(addresses) > 1}
        if repeated and target in ABSOLUTE and program.model in ("65", "67", "97"):
            source = [row for row in driver.call(program.request("dump")) if row[0] == "step"]
            for name in repeated:
                occurrences = [(int(row[1]), int(source[i + 1][1]) if i + 1 < len(source) else 0)
                               for i, row in enumerate(source) if row[2] == "LBL" + name]
                if len(occurrences) == len(mapped[name]):
                    step_entries["label:" + name] = tuple((*steps, dest)
                                                           for steps, dest in zip(occurrences, mapped[name]))
    if program.model == "65":
        defined = {row[2][3:] for row in driver.call(program.request("dump"))
                   if row[0] == "step" and re.fullmatch(r"LBL[A-E]", row[2])}
        implicit = set("ABCDE") - defined
    elif program.model == "95c":
        if not target.startswith("41") and target != program.model:
            slot_entries = {row[1]: row[2] for row in driver.call(program.request("dump", target))
                            if row[0] == "entry"}
        slots = set(re.findall(r"^\s*([a-dA-D])-\d+", program.path.read_text(), re.M))
        if len(slots) == 1:
            implicit = {next(iter(slots)).upper()}
        if target in ("41cx", "41-printer") and len(slots) > 1:
            local = defaultdict(set)
            for row in driver.call(program.request("dump")):
                if row[0] == "slot-step" and re.fullmatch(r"LBL[0-9]", row[3]):
                    number = int(row[3][-1])
                    translated = f"{20 + 10 * int(row[1]) + number:02}"
                    if translated in labels:
                        local[number].add(translated)
            for number, candidates in local.items():
                original = f"{number:02}"
                if len(candidates) == 1 and original not in labels:
                    step_entries["local:" + original] = next(iter(candidates))
    # The converter can use an implicit Classic entry's number for an
    # unrelated HP-41CX helper label. Reader-compatible listings have
    # their own explicit entry labels.
    if staged or program.model != "65" or target != "41cx":
        for letter in "ABCDE":
            if letter in labels or str(10 + ord(letter) - ord("A")) in labels:
                implicit.discard(letter)
    lower = {letter: chr(ord(letter.upper()) + 5) for letter in "abcde"
             if letter not in labels and chr(ord(letter.upper()) + 5) in labels}
    return implicit, lower, slot_entries, register_map, step_entries


def replay(driver, programs, destination, listings, shard, target_models, scenario_filter=None,
           retain_scenarios=()):
    keyboards = {model: Keyboard(driver, model) for model in (*driver.models, "41cx")}
    present = {(p.name, p.model): p for p in programs}
    pairs = defaultdict(list)
    corresponding = set()
    for row in tsv(listings):
        key = row["program"], row["source"]
        if target_models and row["target"] not in target_models:
            continue
        if key in present and row["status"] in ("translated", "native"):
            pairs[row["source"], row["target"]].append(present[key])
            if (row["source"] in ABSOLUTE - {"55"} and row["target"] in ABSOLUTE - {"55"} and
                    row["source_stored"] == row["target_stored"] and row["route"] == "catalog"):
                corresponding.add((*key, row["target"]))
    jobs = defaultdict(list)
    for (_, target), entries in pairs.items():
        published = [entry for entry in entries if entry.examples]
        for entry in published:
            jobs[entry].extend((target, path) for path in entry.examples)
        if not published:
            for entry in sorted(entries, key=lambda p: p.name)[:10]:
                jobs[entry].append((target, None))
    for name, source, target, example in retain_scenarios:
        program = present.get((name, source))
        if program is None or (target_models and target not in target_models):
            continue
        scenario = (target, ROOT / example if example != "sample" else None)
        if scenario not in jobs[program]:
            jobs[program].append(scenario)
    if scenario_filter is not None:
        for program, scenarios in list(jobs.items()):
            jobs[program] = [(target, path) for target, path in scenarios if
                             (program.name, program.model, target,
                              str(path.relative_to(ROOT)) if path else "sample") in scenario_filter]
        jobs = {program: selected for program, selected in jobs.items() if selected}
    selected = list(jobs.items())[shard[0]::shard[1]]
    with tempfile.TemporaryDirectory(prefix="replay-", dir=destination) as temp, \
         (destination / "rom.tsv").open("w", encoding="utf-8") as file:
        scratch = Path(temp).resolve() / "keys.script"
        output = writer(file, REPLAY_COLUMNS)
        for i, (program, scenarios) in enumerate(selected, 1):
            source_runs = {}
            source_entries = {}
            contexts = {}
            for target, example in scenarios:
                key = (program.name, program.model, target, str(example.relative_to(ROOT)) if example else "sample")
                try:
                    classic = bool(example and program.model == "65" and example.suffix == ".examples")
                    original = (example_script(example, program, keyboards[program.model]) if example
                                else "keys: 1 ENTER 2 ENTER 3 ENTER 4 R/S => 0")
                    if program.model in ("67", "97") and target in ("67", "97") and example and \
                            example.suffix == ".examples":
                        adapted = example_script(example, Program(program.name, target, program.path,
                                                                  program.partner), keyboards[target])
                        target_script, target_checks, cropped = adapt_script(adapted, target, target, keyboards)
                    else:
                        adapted = (example_script(example, program, keyboards[program.model], True)
                                   if classic else original)
                        printer_trace = (program.model in ("95c", "97") and target == "41-printer" and
                                         any(line.startswith("print:") and line.rstrip().endswith("***")
                                             for line in adapted.splitlines()))
                        if printer_trace:
                            # In manual printer mode the 82143A emits the
                            # program's print instructions without the source's
                            # keyboard trace on the paper.
                            adapted = "\n".join(line for line in adapted.splitlines()
                                                if not line.startswith("print:") or
                                                printer_checkpoint(line[6:].strip(), program.model))
                        if target not in contexts:
                            contexts[target] = replay_context(driver, program, target)
                        entries = None
                        if any(isinstance(value, tuple) for value in contexts[target][-1].values()):
                            if example not in source_entries:
                                source_script, _, _ = adapt_script(original, program.model, program.model, keyboards)
                                marker = "# classic-card-timing\n" if classic else ""
                                scratch.write_text(marker + source_script, encoding="utf-8")
                                rows = driver.call(program.request("entry-trace", program.model, scratch))
                                source_entries[example] = {int(row[1]): int(row[2])
                                                           for row in rows if row[0] == "entry-hit"}
                            entries = source_entries[example]
                        target_script, target_checks, cropped = adapt_script(
                            adapted, program.model, target, keyboards,
                            (program.name, program.model, target) in corresponding,
                            *contexts[target], source_entries=entries,
                        )
                    if example not in source_runs:
                        source_script, checkpoints, source_crop = adapt_script(original, program.model,
                                                                              program.model, keyboards)
                        marker = "# classic-card-timing\n" if classic else ""
                        source_values, source_error = collect(driver, program, program.model,
                                                              marker + source_script, scratch)
                        source_runs[example] = checkpoints, source_values, source_error, source_crop
                    checkpoints, source_values, source_error, source_crop = source_runs[example]
                except (Unmapped, ValueError, OSError) as exc:
                    output.writerow((*key, "unmapped", "", "", "", "", "", "", str(exc), ""))
                    continue
                if not source_values:
                    output.writerow((*key, "source run failed", "", "", "", "", "", "", source_error, ""))
                    continue
                if cropped or source_crop:
                    output.writerow((*key, "unmapped suffix", "", "", "", "", "", "", cropped or source_crop, ""))
                target_values, target_error = collect(driver, program, target, target_script, scratch)
                if not target_values:
                    output.writerow((*key, "target run failed", "", "", target_script.replace("\n", " / "),
                                     "", "", "", target_error, ""))
                    continue
                target_lines = target_script.splitlines()
                source_checks = list(enumerate(checkpoints, 1))
                if program.model in ("95c", "97") and target == "41-printer" and printer_trace:
                    source_checks = [(index, check) for index, check in source_checks
                                     if not check[1].endswith(f"print: {check[2]}") or
                                     printer_checkpoint(check[2], program.model)]
                for (index, (line, inputs, expected)), (other, _, _) in zip(source_checks, target_checks):
                    source_value = source_values.get(line)
                    target_value = target_values.get(other)
                    if source_value is None or target_value is None:
                        status, precision = "incomplete", ""
                    else:
                        printed = (program.model == "97" and target in ("12c", "38c", "38e") and
                                   expected.endswith(" ***"))
                        status, precision = compare_checkpoint(
                            program.name, program.model, target, index,
                            source_value.removesuffix(" ***") if printed else source_value,
                            target_value, expected.removesuffix(" ***") if printed else expected,
                            example is None)
                    output.writerow((*key, status, index, inputs, " / ".join(target_lines[:other]), expected,
                                     source_value, target_value, source_error or target_error, precision))
            if i % 25 == 0:
                file.flush()
                print(f"Replayed {i}/{len(selected)} source programs", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("calculators", type=Path)
    parser.add_argument("evidence", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--measure-only", action="store_true")
    mode.add_argument("--replay-only", action="store_true")
    mode.add_argument("--summary-only", action="store_true")
    parser.add_argument("--dump-worst", action="store_true", help="Include decoded worst-five listings")
    parser.add_argument("--listings", type=Path, help="Combined static evidence for --replay-only")
    parser.add_argument("--shard", default="0/1", help="Zero-based INDEX/TOTAL for parallel sweeps")
    parser.add_argument("--filter", default="", help="Audit only programs whose evidence path contains this text")
    parser.add_argument("--from-model", action="append", help="Restrict source model, repeatable")
    parser.add_argument("--to-model", action="append", help="Restrict replay target model, repeatable")
    parser.add_argument("--scenarios", type=Path,
                        help="Replay only the program/source/target/example keys in this TSV or TSV.gz")
    parser.add_argument("--bundled65-only", action="store_true",
                        help="Measure the shipped HP-65 card verdicts and cached HP-41 programs")
    args = parser.parse_args()
    try:
        shard = tuple(map(int, args.shard.split("/")))
        index, total = shard
        if not 0 <= index < total:
            raise ValueError
    except ValueError:
        parser.error("--shard needs a zero-based INDEX/TOTAL")
    args.evidence.mkdir(parents=True, exist_ok=True)
    programs, excluded = inventory(args.calculators.resolve().parent)
    programs = [p for p in programs if args.filter in p.name]
    if args.from_model:
        programs = [p for p in programs if p.model in args.from_model]
    if args.bundled65_only:
        programs = [p for p in programs if p.model == "65" and p.name.startswith("cards/")]
    scenario_filter = None
    if args.scenarios:
        opener = gzip.open if args.scenarios.suffix == ".gz" else open
        with opener(args.scenarios, "rt", encoding="utf-8") as file:
            scenario_filter = {tuple(row[key] for key in ("program", "source", "target", "example"))
                               for row in csv.DictReader(file, delimiter="\t")}
    with (args.evidence / "inventory.tsv").open("w", encoding="utf-8") as file:
        output = writer(file, ("program", "source", "second_track", "published_examples"))
        for program in programs:
            output.writerow((
                program.name, program.model, program.partner.name if program.partner else "",
                " | ".join(str(path.relative_to(ROOT)) for path in program.examples),
            ))
    with (args.evidence / "inventory-excluded.tsv").open("w", encoding="utf-8") as file:
        writer(file, ("program", "model", "format", "reason")).writerows(excluded)
    with (args.evidence / "driver.log").open("a", encoding="utf-8") as log:
        driver = Driver(args.binary.resolve(), args.calculators.resolve(), log)
        try:
            if not args.replay_only and not args.summary_only:
                measure(driver, programs[index::total], args.evidence, args.bundled65_only)
            if not args.measure_only and not args.summary_only:
                replay(driver, programs, args.evidence, args.listings or args.evidence / "listings.tsv",
                       shard, args.to_model, scenario_filter)
            if total == 1 and args.listings is None:
                summaries(args.evidence, driver.models)
                grouped_reasons(args.evidence)
                replay_summaries(args.evidence)
                if args.dump_worst:
                    dump_worst(driver, programs, args.evidence)
        finally:
            driver.close()


if __name__ == "__main__":
    main()
