#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fail when a Nonpareil-Lite page outgrows its recorded size limit.

Each model has two limits in size_limits.json. "data" is the packed payload
and the simulator's loader, which minifying does not change. "page" is the
rest: the markup, scripts and styles, limited as packed without minifiers, so
release pages are smaller still.

If a page is meant to grow, pack all the models without --terser and --csso,
then run this with --update and commit the new limits."""
import argparse
import json
import re
from pathlib import Path

from pack import MODELS  # models.py and the CE variants

LIMITS = Path(__file__).with_name("size_limits.json")
SCRIPTS = re.compile(rb'<script id="payload" type="application/json">(.*?)</script>\s*<script>(.*?)</script>', re.S)


def measure(path):
    page = path.read_bytes()
    found = SCRIPTS.search(page)
    if not found:
        raise ValueError(f"{path.name}: not a Nonpareil-Lite page")
    data = len(found[1]) + len(found[2])
    return {"data": data, "page": len(page) - data}


def limit(size, headroom):
    return (size + headroom + 999) // 1000 * 1000


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--files", type=Path, required=True)
    parser.add_argument("--models", nargs="+", choices=MODELS, default=list(MODELS))
    parser.add_argument("--update", action="store_true", help="record limits from these pages")
    args = parser.parse_args()
    sizes = {model: measure(args.files / f"{model}.html") for model in args.models}
    if args.update:
        if set(args.models) != set(MODELS):
            parser.error("update the limits from all the models")
        lines = [f'  {json.dumps(model)}: {{"data": {limit(size["data"], 3000)}, "page": {limit(size["page"], 4000)}}}'
                 for model, size in sizes.items()]
        LIMITS.write_text("{\n" + ",\n".join(lines) + "\n}\n")
        return
    limits = json.loads(LIMITS.read_text())
    failures = [f"{model}: no size limit recorded" for model in MODELS if model not in limits]
    for model, size in sizes.items():
        for part, bytes_ in size.items():
            allowed = limits.get(model, {}).get(part)
            if allowed is not None and bytes_ > allowed:
                failures.append(f"{model}.html: {part} is {bytes_:,} bytes, over its limit of {allowed:,}")
    if failures:
        parser.exit(1, "\n".join(failures) + "\n")
    print(f"{len(sizes)} pages are within their size limits.")


if __name__ == "__main__":
    main()
