#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check command-line aliases against the project's key legends and Program Memory steps."""
from pathlib import Path
import re
import sys

native = Path(__file__).resolve().parents[1] / "native"
source = (native / "headless.c").read_text(encoding="utf-8")
tables = {}
for table, body in re.findall(r"key_name_t key_names_(\w+)\[\] = \{(.*?)\};", source, re.S):
    tables[table] = [(name, int(key), int(shift)) for name, key, shift in
                     re.findall(r'\{"([^"]+)",\s*(-?\d+),\s*(\d+)\}', body)]
    assert len(tables[table]) == body.count("{"), table

primary = {}
for line in (native / "keymaps.txt").read_text(encoding="utf-8").splitlines():
    if line.startswith("model "):
        models = line.split()[1:]
    elif re.match(r"-?\d+ ", line):
        key, name, *_ = line.split()
        for model in models:
            primary[model, int(key)] = name

shifted = {}
for model, body in re.findall(r"np_pm_key np_pm_keys_(\w+)\[\] = \{(.*?)\};",
                              (native / "progmem_tables.h").read_text(encoding="utf-8"), re.S):
    for key, f, g in re.findall(r'\{(\d+), "[^"]*", "([^"]*)", "([^"]*)",', body):
        shifted[model, int(key), 42] = f
        shifted[model, int(key), 43] = g
# Corrections in the ROM-verified mnemonic catalog, including the 12C's blue legends.
for model, shift, code, name in re.findall(r'\{"(\w+)", "(4[23]) (\d+)", "[fg] ([^"]+)"\}',
        (native / "program_mnemonic_voyagers.inc").read_text(encoding="utf-8")):
    key = int(code)
    if key < 10:
        key = (47, 37, 38, 39, 27, 28, 29, 17, 18, 19)[key]
    shifted[model, key, int(shift)] = name
# Non-programmable keys and split legends that share a cell in the layout table.
for model in ("11c", "15c"):
    shifted[model, 47, 42] = "x!"
for key, name in [(19, "MEM"), (27, "D.MY"), (28, "M.DY")]:
    shifted["12c", key, 43] = name
shifted["16c", 35, 42] = "CL PREFIX"
shifted["16c", 35, 43] = "CLx"
shifted["92", -22, 41] = "EEX"
# The HP-41 stores instructions as bytes rather than key numbers.
for row, labels in [(1, "Σ− y^x x^2 10^x e^x"), (2, "CLΣ % ASIN ACOS ATAN"),
                    (3, "- ASN LBL GTO BST"), (4, "CATALOG ISG RTN CLX"),
                    (5, "X=Y? SF CF FS?"), (6, "X<=Y? BEEP P->R R->P"),
                    (7, "X>Y? FIX SCI ENG"), (8, "X=0? PI LASTX VIEW")]:
    for col, label in enumerate(labels.split(), 1):
        shifted["41c", 10 * row + col, 31] = label

# Each line gives alternate spellings of one legend, including the names used by --keys.
spellings = """
Σ+ SIGMA+ S+
Σ− SIGMA- S- Σ-
CLΣ CLSIGMA CLS
√ √X SQRT
X≷Y X<>Y XY
R↓ RDN RDOWN
R↑ RUP
Y^X Yˣ YX
X^2 X² X2
10^X 10ˣ 10X
E^X Eˣ EX
ENTER↑ ENTER
← BSP <- BACK
CAT CATALOG
− -
× * X
÷ /
R/S RS
LASTX LSTX
SIN-1 ASIN
COS-1 ACOS
TAN-1 ATAN
12× 12X
12÷ 12/ 12DIV
Δ% ∆% D% DELTA%
∆DYS DDYS
WEIGHTEDMEAN XW WMEAN
SIMPLEINTEREST INT
BONDPRICE PRICE
BONDYTM YTM
DEPRSL SL
DEPRSOYD SOYD
DEPRDB DB
CLFIN FIN
CLREG CLRREG REG
CLPREFIX PREFIX
CLRPRGM CLPRGM
X≤Y? X<=Y
X=0? X=0
N! FACT X!
X̄ MEAN
S STDEV
FHEX F
π PI
"""
aliases = {}
for line in spellings.upper().splitlines():
    for name in line.split():
        aliases[name] = line.split()[0]

def normalize(name):
    token = name.replace(" ", "").upper()
    return aliases.get(token, token)

families = {"41c": ["41c"], "10c": ["voyager"], "12c": ["12c", "voyager"],
            "11c": ["11c", "11c_15c", "voyager"], "15c": ["15c", "11c_15c", "voyager"],
            "16c": ["16c", "16c_shared"], "91": ["91", "topcat"],
            "92": ["92", "topcat"], "97": ["97", "topcat"]}
bad = total = 0
assert set(tables) == {t for family in families.values() for t in family}
for model, family in families.items():
    for table in family:
        for name, key, shift in tables[table]:
            total += 1
            legend = shifted.get((model, key, shift)) if shift else primary.get((model, key))
            # The ALPHA keyboard on the HP-41 back (back_diagram.c, above_c).
            if model == "41c" and shift == 31 and name in ("ASTO", "ARCL", "CLA"):
                legend = {33: "ASTO", 34: "ARCL", 44: "CLA"}.get(key)
            if not legend or normalize(name) != normalize(legend):
                print("FAIL", model, name, "presses", shift, key, legend)
                bad += 1
print(total, "key names,", bad, "mismatches")
sys.exit(bool(bad))
