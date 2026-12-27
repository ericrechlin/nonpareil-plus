# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the paper keyboard's decimal data offline, including every digit sent to the ROM."""
from collections import Counter
from decimal import Decimal, ROUND_HALF_UP
from pathlib import Path
import re

TABLE = Path(__file__).resolve().parents[1] / "native/hp41_constants.inc"
GROUPS = {
    "Physical constants": {"CODATA22"},
    "Unit conversions": {"SP811", "UK1985", "CFR27", "UK1985_CODATA22_SP811"},
    "Mathematical constants": {"DLMF", "SQRT", "LOG"},
    "Atomic weights": {"CIAAW24", "ABRIDGED24"},
}
NUMBER = r"(-?(?:0|[1-9][0-9]*)(?:\.[0-9]+)?(?:E-?[0-9]{1,2})?)"
VALUE = re.compile(r'VALUE\(([A-Z0-9_]+), "([^"\t]+)", "([^"\t]+)", ' + NUMBER + ', ' + NUMBER + r'\)')


def check():
    group = None
    names = set()
    counts = Counter()
    for index, line in enumerate(TABLE.read_text(encoding="utf-8").splitlines(), 1):
        if not line or line.startswith(("/*", " *")):
            continue
        heading = re.fullmatch(r'GROUP\("([^"]+)", "([^"]+)"\)', line)
        if heading:
            group = heading[1]
            assert group in GROUPS and group not in counts, line
            continue
        value = VALUE.fullmatch(line)
        assert value, (index, line)
        source, name, unit, original, scan = value.groups()
        assert source in GROUPS[group] and name not in names, line
        names.add(name)
        counts[group] += 1
        reference, sent = Decimal(original), Decimal(scan)
        assert reference and -99 <= reference.adjusted() <= 99, line
        assert sent and -99 <= sent.adjusted() <= 99 and len(scan) <= 29, line
        assert len(sent.as_tuple().digits) <= 10, line
        quantum = Decimal(1).scaleb(reference.adjusted() - 9)
        assert sent == reference.quantize(quantum, rounding=ROUND_HALF_UP), line
        assert len(scan + " " + unit) < 80, line
    assert counts.keys() == GROUPS.keys() and counts["Atomic weights"] == 84, counts
    print(f"PASS {len(names)} Wand constants, 10 significant digits, -99..99", dict(counts))


if __name__ == "__main__":
    check()
