#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Copy two Lite sets and build a shared index in the style of Nonpareil-Lite."""
import argparse
import html
import re
from pathlib import Path

from pack import MODELS, render_index

EMU_FAMILIES = {
    "Business": "10b 14b 17b 17bii 19bii",
    "Pioneer": "20s 21s 22s 27s 32s 32sii 42s",
    "Portable computers": "71b",
    "Graphing (HP-28)": "28c 28s",
    "Graphing (HP-38, 39 and 40)": "38g 39g 39gplus 39gs 40g 40gs",
    "Graphing (HP-48, 49 and 50)": "48g 48gii 48gplus 48gx 48s 48sx 49g 49gplus 50g",
}
EMU_MODELS = {model: family for family, models in EMU_FAMILIES.items() for model in models.split()}


def inventory(folder):
    if not folder.is_dir():
        raise ValueError(f"Missing source folder {folder}")
    pages = sorted(path for path in folder.iterdir()
                   if path.is_file() and path.suffix.lower() == ".html" and path.name.lower() != "index.html")
    if not pages:
        raise ValueError(f"No calculator HTML files in {folder}")
    return pages


def describe(path, model_families):
    if not re.fullmatch(r"[a-zA-Z0-9_-]+\.html", path.name, re.I):
        raise ValueError(f"Unsupported calculator filename {path.name}")
    family = model_families.get(path.stem.lower())
    if not family:
        raise ValueError(f"No calculator section for {path}")
    with path.open(encoding="utf-8") as source:
        match = re.search(r"<title>([^<]+)</title>", source.read(16384), re.I)
    if not match:
        raise ValueError(f"No calculator title in {path}")
    return path.name, html.unescape(match[1]).strip(), family


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--nonpareil", type=Path, required=True)
    parser.add_argument("--emu-web", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        npl, emu = inventory(args.nonpareil), inventory(args.emu_web)
        print("Nonpareil-Lite:", ", ".join(p.name for p in npl))
        print("emu-web Lite:", ", ".join(p.name for p in emu))
        used = {}
        for path in npl + emu:
            name = path.name.casefold()
            if name in used:
                replacement = path.with_name("emu-web-" + path.name).name
                raise ValueError(f"Filename collision between {used[name]} and {path}. "
                                 f"Proposed rename for {path.name} in {path.parent}: {replacement}.")
            used[name] = path
        if args.output.resolve() in {args.nonpareil.resolve(), args.emu_web.resolve()}:
            raise ValueError("Choose a separate output directory.")
        entries = [describe(p, {model: spec["family"] for model, spec in MODELS.items()}) for p in npl]
        entries.extend(describe(p, EMU_MODELS) for p in emu)
        args.output.mkdir(parents=True, exist_ok=True)
        for path in npl + emu:
            original = path.read_bytes()
            copy = args.output / path.name
            copy.write_bytes(original)
            if copy.read_bytes() != original:
                raise ValueError(f"Copied calculator differs from {path}")
        print(f"Verified {len(emu)} emu-web Lite copies byte for byte.")
        (args.output / "index.html").write_text(render_index(entries, "HP Calculator Emulators"), encoding="utf-8")
        print(f"Indexed {len(entries)} calculators.")
    except ValueError as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
