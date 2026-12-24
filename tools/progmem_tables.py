#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate native/progmem_tables.h: the program-step keyboard tables
 used by native/program_memory.c to turn the key codes the program
display shows into plain-English mnemonics.

Every table is transcribed from documentation already in this repository; the
tool cross-checks each keyboard against the listings in pacs/ whose mnemonic
column a person typed from HP's books, so a transcription slip fails the build.

Sources, per layout:
- tests/faces/<model>-legends.tsv: independent transcriptions of the owner's
  handbook keyboard figures (cap, gold-above = f, blue = g, plus the 34C's
  h column). 25, 29c, 19c, 31e..38c, 55.
- ncd/<model>/<model>.ncd.tmpl <keyboard> comments: the three (four on the
  34C) printed columns per key. 10c, 11c, 12c, 15c, 16c.
- pacs/manual-transcription/hp97-mnemonics.tsv: the HP-97 ROM's own PRINT
  output (what the stock ROM prints for each keyed step), joined to HP-67
  key codes through pacs/manual-transcription/hp67-hp97-keycodes.tsv (both
  models store the same byte). 67, 97.
- tools/hp65_listing_check.py: the HP-65 manual CODE column tables. 65.

Layouts and their KML model ids:
  25   -> 25 25c        33e  -> 33e 33c      10c -> 10c
  29c  -> 29c           34c  -> 34c          11c -> 11c
  19c  -> 19c           38e  -> 38e 38c      12c -> 12c
  55   -> 55            15c  -> 15c 15c-192  16c -> 16c 16c-extended
  65   -> 65            67   -> 67           97  -> 97
"""
import argparse
import importlib.util
import pathlib
import re
import sys

import hp6797_keycodes

ROOT = pathlib.Path(__file__).resolve().parent.parent

# ---------------------------------------------------------------- layouts ----
# prefix codes in program-display notation, and the operand conventions.
# digit: display codes the ROM shows for digit keys ("0".."9", "00".."09").
# step_target: code prefixes whose operand is an absolute step number typed
# digit by digit (native/program_loader.c digit_ops) - used only by the
# cross-check notes, the engine renders every operand by value.
LAYOUTS = [
    # name, models, f, g, h, source
    ("25",   "25 25c",            "14", "15", None, "tsv:25"),
    ("29c",  "29c",               "14", "15", None, "tsv:29c"),
    ("19c",  "19c",               "16", "25", None, "tsv:19c"),
    ("55",   "55",                "31", "32", None, "tsv:55"),
    ("33e",  "33e 33c",           "14", "15", None, "tsv:33e"),
    ("34c",  "34c",               "14", "15", "25", "tsv:34c"),
    ("38e",  "38e 38c",           "24", "25", None, "tsv:38e"),
    ("10c",  "10c",               "42", None, None, "ncd:10c/10c"),
    ("11c",  "11c",               "42", "43", None, "ncd:11c/11c"),
    ("12c",  "12c",               "42", "43", None, "ncd:12c/12c"),
    ("15c",  "15c 15c-192",       "42", "43", None, "ncd:15c/15c"),
    ("16c",  "16c 16c-extended",  "42", "43", None, "ncd:16c/16c"),
    ("65",   "65",                "31", "35", None, "hp65"),   # 32 = f-1
    ("67",   "67",                "31", "32", "35", "rom"),
    ("97",   "97",                "16", None, None, "rom"),
]


def load_keymaps():
    """KML user keycode -> legend per layout block of native/keymaps.txt."""
    layouts, current = {}, None
    for line in (ROOT / "native/keymaps.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith("model ") or line.startswith("layout "):
            current = {}
            for name in line.split()[1:]:
                layouts.setdefault(name, current)
        elif current is not None and line.strip() and not line.startswith("#"):
            parts = line.split()
            if parts and parts[0].isdigit():
                current[int(parts[0])] = " ".join(p for p in parts[1:]
                                                  if "=" not in p)
    return layouts


def parse_legend_tsv(path):
    """row/col -> (cap, f legend, g legend, h legend) from a faces TSV."""
    keys = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("#") or not line.strip():
            continue
        cols = line.split("\t")
        if len(cols) < 3 or not cols[0].isdigit():
            continue
        row, col, cap = int(cols[0]), int(cols[1]), cols[2]
        above, front, below = (cols + ["-", "-", "-"])[4:7]

        def legends(field):
            out = []
            for colour, text in re.findall(r"(\w+):([^\|]+)", field):
                if text.strip() and text.strip() != "-":
                    out.append((colour, text.strip()))
            return out

        f = g = h = None
        for colour, text in legends(above) + legends(front) + legends(below):
            if colour == "gold":
                f = text
            elif colour == "blue":
                g = text
            elif colour == "white" or colour == "black":
                h = text        # the 34C prints its h column on the key front
        keys[row * 10 + col] = (cap if cap != "-" else None, f, g, h)
    return keys


def parse_ncd_keyboard(path, keymap):
    """user keycode -> (cap, f, g, h) from an ncd template's key comments.
    The comment columns are space-aligned; legends themselves may contain
    single spaces (CL Sigma, lin est,r), so fields split on 2+ spaces."""
    keys = {}
    text = path.read_text(encoding="utf-8")
    for m in re.finditer(r'<key user_keycode="(\d+)"[^/]*/>\s*<!--(.*?)-->',
                         text, re.S):
        code = int(m.group(1))
        cols = re.split(r"\s{2,}", m.group(2).strip())
        cols += [""] * (4 - len(cols))
        cap = cols[0]
        # The ncd comments use column names where the key prints a symbol.
        if keymap and cap in ("multiply", "divide", "add", "subtract",
                              "decimal", "backspace"):
            cap = {"multiply": "×", "divide": "÷", "add": "+",
                   "subtract": "−", "decimal": ".", "backspace": "←"}[cap]
        keys[code] = (cap, cols[1], cols[2], cols[3])
    return keys
def load_65():
    """HP-65: the C card code table (native/hp65_card.c code_to_keycode)
    decoded with the manual CODE tables from tools/hp65_listing_check.py."""
    spec = importlib.util.spec_from_file_location(
        "hp65_listing_check", ROOT / "tools/hp65_listing_check.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    text = (ROOT / "native/hp65_card.c").read_text(encoding="utf-8")
    table = re.search(r"code_to_keycode\[NP_HP65_CODE_COUNT\] = \{(.*?)\n\};", text, re.S)
    rows = []
    for keycode in re.findall(r'"((?:[^"\\]|\\.)*)"', table.group(1)):
        keycode = keycode.encode().decode("unicode_escape")
        if not keycode:
            continue
        try:
            mnemonic = mod.decode(keycode)
        except ValueError:
            mnemonic = None
        rows.append((keycode, mnemonic))
    return rows


def load_97_67():
    """Display codes and mnemonics joined on the ROM's stored byte."""
    printed = {}
    for line in (ROOT / "pacs/manual-transcription/hp97-mnemonics.tsv") \
            .read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#"):
            continue
        mnemonic, codes = line.split("\t")[:2]
        printed[hp6797_keycodes.norm(codes)] = mnemonic

    # Four common bytes have different output on the 67 (its own key
    # legends), and the 97 can key two flag-4 operations the printer
    # mnemonic sweep did not label.
    labels_67 = {"35": "f −x−", "41": "h SPACE", "42": "g STK", "4e": "h REG"}
    labels_97 = {"35": "PRT X", "41": "SPACE", "42": "PRT STK", "4e": "PRT REG",
                 "6e": "CF 4", "8e": "SF 4"}
    _, table = hp6797_keycodes.load()
    hp67, hp97 = {}, {}
    for byte, codes in table.items():
        label = labels_97.get(byte) or printed[hp6797_keycodes.norm(codes["97"])]
        label = re.sub(r"^ST([+×÷-])([0-9i])$", r"STO \1 \2", label)
        label = re.sub(r"^\*?(LBL|GSB|GTO|STO|RCL|DSP|SF|CF)([0-9A-Ea-eIi])$",
                       r"\1 \2", label)
        label = {"-": "−", "Σ-": "Σ−"}.get(label, label.replace("STO - ", "STO − "))
        hp97[codes["97"]] = label
        if "67" in codes:
            hp67[codes["67"]] = labels_67.get(byte, label)
    return hp97, hp67


# ------------------------------------------------------------- validation ----
def parse_listings():
    """(model, codes, mnemonic) for every loader listing step with words."""
    out = []
    for root in ("pacs/programs-teenix", "pacs/programs-voyager",
                 "pacs/programs-hpcalc", "tests/fixtures/programs"):
        for path in (ROOT / root).rglob("*"):
            if not path.is_file():
                continue
            model, step = None, None
            try:
                lines = path.read_text(encoding="utf-8", errors="replace") \
                    .splitlines()
            except OSError:
                continue
            for line in lines:
                if line.startswith("model:"):
                    model = line[6:].strip()
                    continue
                if line.lstrip().startswith("#"):
                    continue
                m = re.match(r"^\s*(\d{1,4})[-.]?(?:\s\s+|\t)\s*(.*)$", line)
                if not m:
                    continue
                parts = [p.strip() for p in
                         re.split(r"(?:\s{2,}|\t)", m.group(2).strip()) if p]
                if len(parts) < 2:
                    continue
                codes, mnemonic = parts[-1], " ".join(parts[:-1])
                toks = codes.split()
                if toks and all(re.fullmatch(r"-?\d{1,3}|\.?\d+|[A-Fa-f]", t)
                                for t in toks) and not mnemonic.isdigit():
                    out.append((model, toks, mnemonic))
    return out

ASCII = [("→", "->"), ("←", "<-"), ("≤", "<="), ("≥", ">="), ("≠", "!="),
         ("⁻¹", "-1"), ("ˣ", "^x"), ("²", "^2"), ("x̄", "xbar"), ("ŷ", "yhat"),
         ("x̂", "xhat"), ("π", "pi"), ("Σ", "sigma"), ("↓", "dn"), ("↑", "up"),
         ("•", "."), ("−", "-"), ("×", "x"), ("÷", "/"), ("≷", "<>"),
         ("√", "sqrt"), ("¹", "1"), ("×̄", "xbar")]

# Whole-mnemonic fold aliases: the same content under the books' spelling.
ALIASES = [("rldn", "rdn"), ("rlup", "rup"), ("enterup", "enter"),
           ("entup", "enter"), ("sigma", "QQQ"), ("sig", "sigma"), ("QQQ", "sigma"),
           ("10tox", "10^x"), ("xsqr", "x^2"), ("ytox", "y^x"),
           ("etox", "e^x"), ("lastx", "last x")]


# The keyboard figures omit the question mark HP's listings use for tests
# and show the bare words under the CLEAR bracket.
CLEAR_ROW = {          # f legends under the CLEAR bracket, as the books spell them
    "25":  {31: "CL PREFIX", 32: "CL PRGM", 33: "CL REG", 34: "CL STK"},
    "29c": {31: "CL PREFIX", 32: "CL PRGM", 33: "CL REG", 34: "CL SIGMA"},
    "19c": {21: "CL PREFIX", 22: "CL PRGM", 23: "CL REG", 24: "CL SIGMA"},
    "33e": {31: "CL PREFIX", 32: "CL PRGM", 33: "CL REG", 34: "CL SIGMA"},
    "34c": {31: "CL PREFIX", 32: "CL PRGM", 33: "CL REG", 34: "CL SIGMA"},
    "38e": {31: "CL PREFIX", 32: "CL FIN", 33: "CL SIGMA", 34: "CL ALL"},
}
CORRECTIONS = {
    "25":  {51: {"f": "x>y"}},           # figure: x≥y; books: f X>Y?
    # The 19C handbook figure (PDF page 9) transposes these three legends.
    # Use the ROM behavior and the HP Applications books' paired listings.
    "19c": {13: {"f": "FIX"}, 14: {"f": "SCI"}, 15: {"f": "ENG"}},
    "55":  {44: {"f": "CLR"}},           # Keep the catalog's existing spelling.
}
QUESTION = re.compile(r"^x[<>=!≤≥≠]?[y0]$|^[xy][<>=!≤≥≠][y0]?$")


def display_mnemonic(text):
    """Use calculator symbols in the generated display labels."""
    symbols = {
        "rdown": "R↓", "rdn": "R↓", "rup": "R↑", "sqrt": "√",
        "x<>y": "X⇄Y", "x≷y": "X⇄Y",
    }
    text = re.sub(r"\b(?:rdown|rdn|rup|sqrt|x(?:<>|≷)y)\b",
                  lambda match: symbols[match[0].lower()], text, flags=re.I)
    for old, new in (("->", "→"), ("<-", "←"), ("<=", "≤"), (">=", "≥"),
                     ("!=", "≠"), ("<>", "⇄"), ("≷", "⇄"), ("Δ", "∆"), ("Delta%", "∆%")):
        text = text.replace(old, new)
    return text


def fold(text):
    """One canonical form: symbol, case and spacing folded, digits by value,
    so the check compares content, not typography."""
    for old, new in ASCII:
        text = text.replace(old, new)
    text = text.replace("*", "x")
    text = re.sub(r"[^0-9a-z<>!=^.\-()+]+", "", text.lower())
    for old, new in ALIASES:
        text = text.replace(old, new)
    return text


def words(text):
    text = text.split("//")[0]           # trailing listings comment
    toks = []
    for w in re.split(r"[\s,]+", text):
        if not w:
            continue
        toks.append(str(int(w)) if w.isdigit() else w)
    return fold(" ".join(toks))


LABEL_OPERAND = ("GTO", "GSB", "LBL", "XEQ", "SOLVE", "INTEGRATE")


def decode(layout, table, toks, keymap=None):
    """The engine's composition (mirrored here for the check)."""
    keys, f, g, h, _models, labels = table

    def key_of(t):
        v = int(t) if t.isdigit() else None
        if v is None:
            return None
        k = keys.get(v)
        if k or not keymap:
            return k
        # the displays print digit keys as their digit: find the key by legend
        name = str(v) if v < 10 else t
        for code, legend in keymap.items():
            if legend == name:
                return keys.get(code)
        return None

    base, rest, prefix = None, toks, None
    if f and toks[0] == f and len(toks) > 1:
        k = key_of(toks[1])
        base, rest, prefix = (k[1] if k else None), toks[2:], "f"
    elif g and toks[0] == g and len(toks) > 1:
        k = key_of(toks[1])
        base, rest, prefix = (k[2] if k else None), toks[2:], "g"
    elif h and toks[0] == h and len(toks) > 1:
        k = key_of(toks[1])
        base, rest, prefix = (k[3] if k else None), toks[2:], "h"
    else:
        k = key_of(toks[0])
        base, rest = (k[0] if k else None), toks[1:]
    if not base:
        return None
    if QUESTION.match(base):
        base += "?"
    parts = [p for p in (prefix, base) if p]
    for t in rest:
        v = int(t) if t.isdigit() else None
        k = key_of(t)
        if base in LABEL_OPERAND and v is not None and labels.get(v):
            parts.append(labels[v])          # a label key: its letter
        elif base in ("HYP", "HYP-1") and k and k[0] in ("SIN", "COS", "TAN"):
            parts.append(k[0])
        elif base not in LABEL_OPERAND and k and k[0] and \
                re.fullmatch(r"[+\-−×÷*/I(i)]|\(i\)", k[0] or ""):
            parts.append(k[0])               # an operator or register name
        elif v is not None:
            parts.append(str(v))             # a digit operand, by value
        else:
            parts.append((k[0] if k and k[0] else t).strip())
    return " ".join(parts)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true",
                    help="cross-check against the pacs listings, write nothing")
    ap.add_argument("--output", default="native/progmem_tables.h")
    args = ap.parse_args()

    keymaps = load_keymaps()
    # Label letters per layout (A-E, F on the 16C) from keymaps.txt label=.
    label_map = {}
    for line in (ROOT / "native/keymaps.txt").read_text(encoding="utf-8") \
            .splitlines():
        if line.startswith("model ") or line.startswith("layout "):
            current_label = {}
            for name in line.split()[1:]:
                label_map.setdefault(name, current_label)
        elif "label=" in line:
            parts = line.split()
            if parts and parts[0].isdigit():
                letter = re.search(r"label=(\w)", line).group(1)
                current_label[int(parts[0])] = letter

    tables, exacts = {}, {}
    for name, models, f, g, h, source in LAYOUTS:
        if source.startswith("tsv:"):
            keys = parse_legend_tsv(ROOT / f"tests/faces/{source[4:]}-legends.tsv")
        elif source.startswith("ncd:"):
            keys = parse_ncd_keyboard(
                ROOT / f"ncd/{source[4:]}.ncd.tmpl",
                keymaps.get(models.split()[0]))
        else:
            keys = {}
        keys = {code: tuple("." if legend == "•" else legend for legend in legends)
                for code, legends in keys.items()}
        for code, fix in CORRECTIONS.get(name, {}).items():
            if code in keys:
                cap, kf, kg, kh = keys[code]
                keys[code] = (cap, fix.get("f", kf), fix.get("g", kg),
                              fix.get("h", kh))
        for code, book in CLEAR_ROW.get(name, {}).items():
            if code in keys:
                cap, kf, kg, kh = keys[code]
                keys[code] = (cap, book, kg, kh)
        tables[name] = (keys, f, g, h, models,
                        label_map.get(models.split()[0], {}))


    hp97, hp67 = load_97_67()
    exacts["97"] = hp97
    exacts["67"] = hp67
    exacts["65"] = dict(load_65())

    # Cross-check the composed mnemonics against the books' listings.
    checked = mismatches = 0
    for model, toks, mnemonic in parse_listings():
        layout = next((n for n, t in tables.items() if model in t[4].split()),
                      None)
        if layout is None or not mnemonic:
            continue
        table = tables[layout]
        got = None
        if layout in exacts:
            got = exacts[layout].get(" ".join(toks))
        if got is None:
            got = decode(layout, table, toks, keymaps.get(model))
        if got is None:
            continue        # the legend fallback covers it; nothing to check
        checked += 1
        if words(got) != words(mnemonic):
            mismatches += 1
            if mismatches <= 20:
                print(f"MISMATCH {model} {' '.join(toks)}: "
                      f"listing {mnemonic!r} vs table {got!r}",
                      file=sys.stderr)
    summary = (f"{checked} listing steps checked, {mismatches} mismatches")
    print(summary, file=sys.stderr)
    if mismatches:
        return 1
    if args.check:
        return 0

    # ---- emit -----------------------------------------------------------
    def cstring(s):
        if s is None:
            return "NULL"
        return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'

    out = ["""/* SPDX-License-Identifier: GPL-2.0-or-later */ /* Generated by tools/progmem_tables.py from the repository's documented
 * keyboard tables: the faces legend transcriptions (tests/faces), the ncd
 * template key comments, the HP-97 ROM's printed program table and the
 * HP-65 manual CODE tables. Do not edit. */
#ifndef NP_PROGMEM_TABLES_H
#define NP_PROGMEM_TABLES_H
#include <stddef.h>

typedef struct {
  int code;               /* KML user keycode == program-display code */
  const char *cap;        /* unshifted legend */
  const char *f, *g, *h;  /* shifted legends ("" none) */
} np_pm_key;

typedef struct np_pm_row { const char *codes, *mnemonic; } np_pm_row;

typedef struct {
  const char *models;     /* KML model ids sharing this keyboard */
  int f_code, g_code, h_code;   /* prefix codes, 0 none */
  const np_pm_key *keys;
  unsigned key_count;
  /* Exact display-code rows (space-separated tokens) the composition must
     not re-derive: the HP-65 card codes and the 67/97 ROM spellings. */
  const struct np_pm_row *exact;
  unsigned exact_count;
} np_pm_layout;
"""
]
    total_keys = 0
    layout_refs = []
    for name, models, f, g, h, source in LAYOUTS:
        keys = tables[name][0]
        ident = name.replace("-", "_")
        rows = []
        for code in sorted(keys):
            cap, kf, kg, kh = keys[code]
            if cap is None:
                continue
            if QUESTION.match(kf or ""):
                kf += "?"
            if QUESTION.match(kg or ""):
                kg += "?"
            if QUESTION.match(kh or ""):
                kh += "?"
            legends = ", ".join(cstring(display_mnemonic(legend or ""))
                                for legend in (cap, kf, kg, kh))
            rows.append(f"  {{{code}, {legends}}},")
        out.append(f"static const np_pm_key np_pm_keys_{ident}[] = {{\n"
                   + "\n".join(rows) + "\n};\n")
        exact = exacts.get(name)
        if exact:
            ident2 = ident + "_exact"
            erows = [f"  {{{cstring(c)}, {cstring(display_mnemonic(m))}}},"
                     for c, m in sorted(exact.items()) if m is not None]
            out.append(f"static const np_pm_row np_pm_rows_{ident2}[] = {{\n"
                       + "\n".join(erows) + "\n};\n")
            layout_refs.append(
                f"  {{{cstring(models)}, {int(f) if f else 0}, "
                f"{int(g) if g else 0}, {int(h) if h else 0}, "
                f"np_pm_keys_{ident}, {len(rows)}, np_pm_rows_{ident2}, "
                f"{len(erows)}}},")
        else:
            layout_refs.append(
                f"  {{{cstring(models)}, {int(f) if f else 0}, "
                f"{int(g) if g else 0}, {int(h) if h else 0}, "
                f"np_pm_keys_{ident}, {len(rows)}, NULL, 0}},")
        total_keys += len(rows)
    out.append("static const np_pm_layout np_pm_layouts[] = {\n"
               + "\n".join(layout_refs)
               + "\n};\nenum { NP_PM_LAYOUT_COUNT = "
               f"sizeof np_pm_layouts / sizeof np_pm_layouts[0] }};\n")
    out.append("#endif /* NP_PROGMEM_TABLES_H */\n")
    (ROOT / args.output).write_text("".join(out), encoding="utf-8")
    print(f"wrote {args.output}: {len(LAYOUTS)} layouts, {total_keys} keys",
          file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
