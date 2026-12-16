#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Keep host key bindings only for the calculators in a Lite engine."""
import argparse
from pathlib import Path
import sys

from models import MODELS, engine_for

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from keymap import TYPED_MODELS, header, load


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    specs = [(name, spec) for name, spec in MODELS.items() if engine_for(name) == args.engine]
    models = {spec.get("base", name) for name, spec in specs}
    if not models:
        parser.error(f"unknown Lite engine {args.engine}")
    # The listing importer needs the source calculator's legends even when it
    # translates a program for a different calculator.
    labels = models.copy()
    if any(spec.get("programs") for _, spec in specs):
        labels.update(name for name, spec in MODELS.items() if spec.get("programs"))
    layouts = [(layout, table) for layout, table in load() if labels.intersection(layout.models)]
    mapped = {model for layout, _ in layouts for model in layout.models}
    if missing := models - mapped - TYPED_MODELS:
        parser.error(f"missing keyboard layouts for {', '.join(sorted(missing))}")
    # The generated table's include guard suppresses the complete table in the shared keymap code.
    args.output.write_text(header(layouts, bound_models=models) + '\n#include "keymap.c"\n', encoding="utf-8")


if __name__ == "__main__":
    main()
