#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate canonical Program Library candidates from a staged archive."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import gzip
import hashlib
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import unicodedata
import xml.etree.ElementTree as ET

from hp41_raw_compile import compile_listing, load_table, load_xrom

ROOT = Path(__file__).resolve().parent


def ascii_comment(line):
    substitutions = str.maketrans({
        "—": "--", "–": "-", "−": "-", "×": "*", "÷": "/", "’": "'", "‘": "'",
        "“": '"', "”": '"', "…": "...", "π": "pi", "Σ": "Sigma", "σ": "sigma",
        "α": "alpha", "β": "beta", "δ": "delta", "°": " degrees", "±": "+/-",
        "≤": "<=", "≥": ">=", "≠": "!=", "⇄": "<>", "→": "->", "←": "<-",
    })
    text = unicodedata.normalize("NFKD", line.translate(substitutions))
    return "".join(c if c.isascii() else f"\\u{ord(c):04x}"
                   for c in text if not unicodedata.combining(c))


def comments(source, kind):
    """Keep source and commentary, including historical annotations on steps."""
    for line in source.splitlines():
        text = line.strip()
        if not text:
            continue
        if text.startswith(("#", ";")):
            note = text[1:].strip()
            if not note.startswith("model:"):
                yield ascii_comment(note)
        elif text.startswith(("title:", "source:", "name:")):
            yield ascii_comment(text)
        elif kind == "listing":
            annotation = text.find("#")
            if annotation > 0 and text[annotation - 1].isspace() and text[annotation + 1:annotation + 2].isspace():
                yield ascii_comment(f"Step {text.split()[0]}: {text[annotation + 1:].strip()}")


def convert(source, entry, probe, opcodes, xrom, translation_notes):
    kind, model = entry.get("format", "listing"), entry.get("model")
    original = source.read_text(encoding="utf-8")
    if kind == "hp75":
        lines = [line for line in original.splitlines() if re.match(r"^\d+ ", line)]
        if len(lines) != int(entry.get("steps")):
            raise ValueError("BASIC line count changed")
        header = b"# model: 75c\n"
        body = ("\n".join(lines) + "\n").encode("ascii")
    else:
        path = source
        with tempfile.TemporaryDirectory(prefix="listing-archive-") as temporary:
            if kind == "hp41":
                path = Path(temporary) / "original.raw"
                path.write_bytes(compile_listing(original, opcodes, xrom))
            result = subprocess.run([probe, model, path], capture_output=True)
            if result.returncode:
                raise ValueError(result.stderr.decode().strip())
        model_line, body = result.stdout.split(b"\n", 1)
        header = model_line + b"\n"
    annotations = b"".join(f"# {note}\n".encode("ascii") for note in translation_notes)
    notes = b"".join(f"# {line}\n".encode("ascii") for line in comments(original, kind))
    return header + annotations + notes + body


def pack(output, package, names):
    """Keep the verified text compact and byte-reproducible in the source tree."""
    with package.open("wb") as file, gzip.GzipFile(filename="", mode="wb", fileobj=file, mtime=0) as compressed:
        with tarfile.open(fileobj=compressed, mode="w|") as archive:
            for name in sorted(names):
                path = output / name
                member = tarfile.TarInfo(name)
                member.size = path.stat().st_size
                with path.open("rb") as listing:
                    archive.addfile(member, listing)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("probe", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--jobs", type=int, default=1)
    parser.add_argument("--package", type=Path)
    args = parser.parse_args()
    opcodes = load_table(ROOT / "hp41_opcodes.tsv")
    xrom = load_xrom(ROOT / "hp41_xrom_names.tsv")
    translation_notes = {}
    for line in (ROOT.parent / "pacs/program-listing-translation.tsv").read_text(encoding="utf-8").splitlines():
        path, note = line.split("\t", 1)
        translation_notes.setdefault(path, []).append(note)
    entries = [entry for entry in ET.parse(args.archive / "library.xml").findall(".//program")
               if entry.get("format") != "hp75raw"]

    def run(entry):
        relative = entry.get("file")
        source, target = args.archive / relative, args.output / relative
        try:
            data = convert(source, entry, args.probe, opcodes, xrom, translation_notes.get(relative, ()))
            if not data.isascii() or hashlib.sha256(source.read_bytes()).hexdigest() != entry.get("sha256"):
                raise ValueError("expected ASCII output and the pinned archive")
        except (OSError, ValueError) as error:
            return relative, None, None, str(error)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        return relative, entry.get("sha256"), hashlib.sha256(data).hexdigest(), None

    digests = []
    failures = 0
    with ThreadPoolExecutor(max_workers=args.jobs) as workers:
        for relative, original, candidate, error in workers.map(run, entries):
            if error is not None:
                print(f"{relative}\t{error}")
                failures += 1
            else:
                digests.append((relative, original, candidate))
    print(f"{len(digests)} converted, {failures} failed")
    if failures:
        return 1
    (args.output / "sources.tsv").write_text(
        "".join(f"{original}\t{candidate}\t{name}\n" for name, original, candidate in sorted(digests)),
        encoding="utf-8")
    if args.package:
        pack(args.output, args.package, ["sources.tsv", *(name for name, *_ in digests)])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
