#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compile an HP-41 mnemonic listing (a printer tape or a book listing) to RAW.

The RAW file is a program of the 41's own byte code, imported by
native/hp41_program.c (np_hp41_import_raw, which also normalizes jump
offsets). The one-byte function table is tools/hp41_opcodes.tsv, derived from
the real ROM (tools/hp41_opcode_table.py); operand forms follow the ROM's own
listing, checked by tools/hp41_raw_check.py.

usage: hp41_raw_compile.py <listing.txt> <out.raw> [--table opcodes.tsv] [--modules printer,time,...]

Module functions (PRA, PRX, CLK24, ALENG ...) compile to XROM n,m from
tools/hp41_xrom_names.tsv (derived from the ROM; default sets: printer, time,
extfuns, cardrdr, wand; 'cx' for the 41CX built-ins).

Listing lines (step numbers optional; ';' starts a comment):
  LBL "NAME"   LBL 05   LBL A      END         GTO "NAME"  XEQ "NAME"  GTO 05
  XEQ IND 05   RCL 12   STO IND X  ST+ 03      FIX 4       XROM 05,35
  "TEXT"       ⊢"TEXT" (append)     1.5E-3      -12         X<>Y  ENTER↑  Σ+ ...
  BYTES 1D F2 41 42       synthetic: the bytes as written
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent

# glyphs printed on tapes -> the canonical ASCII names of hp41_opcodes.tsv
GLYPHS = [("Σ+", "SIGMA+"), ("Σ-", "SIGMA-"), ("Σ−", "SIGMA-"), ("CLΣ", "CLSIGMA"), ("ΣREG", "SIGMAREG"),
          ("X²", "X^2"), ("X↑2", "X^2"), ("√X", "SQRT"), ("√x", "SQRT"), ("Y↑X", "Y^X"), ("YˣX", "Y^X"),
          ("10↑X", "10^X"), ("E↑X-1", "E^X-1"), ("E↑X", "E^X"), ("ENTER↑", "ENTER^"), ("R↑", "R^"), ("R↓", "RDN"),
          ("≠", "#"), ("≤", "<="), ("≥", ">="), ("−", "-"), ("×", "*"), ("÷", "/"), ("→", "-"), ("←", "<-"),
          ("“", '"'), ("”", '"'), ("‟", '"'), ("⊢", "|-"), ("├", "|-"), ("⊦", "|-")]

# operand-taking functions: name -> opcode (ROM listing; see hp41_opcodes.tsv notes)
OPERAND = {"RCL": 0x90, "STO": 0x91, "ST+": 0x92, "ST-": 0x93, "ST*": 0x94, "ST/": 0x95, "ISG": 0x96,
           "DSE": 0x97, "VIEW": 0x98, "SIGMAREG": 0x99, "ASTO": 0x9A, "ARCL": 0x9B, "FIX": 0x9C, "SCI": 0x9D,
           "ENG": 0x9E, "TONE": 0x9F, "SF": 0xA8, "CF": 0xA9, "FS?C": 0xAA, "FC?C": 0xAB, "FS?": 0xAC,
           "FC?": 0xAD, "X<>": 0xCE}
SHORT = {"RCL": 0x20, "STO": 0x30}                      # RCL/STO 00-15 are one byte
STACK = {"T": 0x70, "Z": 0x71, "Y": 0x72, "X": 0x73, "L": 0x74}
SYNTH = {c: 0x75 + i for i, c in enumerate("MNOPQ")}    # synthetic registers shown by the ROM
SYNTH.update({c: 0x66 + i for i, c in enumerate("ABCDEFGHIJ")})
SYNTH.update({c: 0x7B + i for i, c in enumerate("abcde")})


class CompileError(Exception):
    pass


def load_table(path):
    byname = {}
    for line in Path(path).read_text().splitlines():
        if line.startswith("#") or not line.strip():
            continue
        b, _shown, name = line.split("\t")
        byname[name] = int(b, 16)
    # input spellings of the same functions
    byname.update({"X!=0?": byname["X#0?"], "X!=Y?": byname["X#Y?"], "X<>0?": byname["X#0?"],
                   "X<>Y?": byname["X#Y?"], "SQRT": byname["SQRT"], "SQRT(X)": byname["SQRT"]})
    return byname


XROM_SETS = ("printer", "time", "extfuns", "cx", "cardrdr", "wand")   # default module functions


def load_xrom(path, sets=XROM_SETS):
    """Module function names -> (XROM id, function), from the ROM-derived table. A name listed under two
    ids (an alias in the module's low page) takes the id that holds most of the set's names."""
    rows = []
    count = {}
    for line in Path(path).read_text().splitlines():
        if line.startswith("#") or not line.strip():
            continue
        st, n, f, shown = line.split("\t")
        if st in sets:
            rows.append((st, int(n), int(f), shown))
            count[(st, int(n))] = count.get((st, int(n)), 0) + 1
    names = {}
    for st, n, f, shown in rows:
        old = names.get(shown)
        if old is None or count[(st, n)] > old[2]:
            names[shown] = (n, f, count[(st, n)])
    return {k: (v[0], v[1]) for k, v in names.items()}


def normalise(s):
    for a, b in GLYPHS:
        s = s.replace(a, b)
    return s


def strip_steps(lines):
    """Drop printed step numbers when every line carries the next one."""
    items = [l for l in lines if l.strip()]
    n = 0
    for l in items:
        m = re.match(r"\s*(\d{1,3})(\s|$)", l)
        if not m or int(m.group(1)) != n + 1:
            return lines
        n += 1
    return [re.sub(r"^\s*\d{1,3}\s?", "", l, count=1) for l in lines]


def register(tok, ind=False, digits=False):
    """Operand byte for 'nn', a stack letter or a synthetic register."""
    t = tok.strip()
    if re.fullmatch(r"\d{1,2}", t):
        v = int(t)
    elif t in STACK:
        v = STACK[t]
    elif t in SYNTH:
        v = SYNTH[t]
    elif t == "|-":
        v = 0x7A
    else:
        raise CompileError(f"bad operand {tok!r}")
    if digits and v > 9 and not ind:
        raise CompileError(f"{tok!r}: this function takes one digit")
    return v | (0x80 if ind else 0)


# characters of the 41's set that listings print and the ALPHA keyboard keys (found with
# tests/hp41_keyed.c: ALPHA, shift <key>, read back the byte); \xHH writes any other byte
CHARS = {"\u2191": 0x5E, "\u03a3": 0x7E, "\u2260": 0x1D, "\u0394": 0x0D, "|-": 0x7F}


def encode_chars(s):
    """Bytes for printed characters: glyphs of the 41's set, \\xHH escapes, plain Latin-1."""
    out = bytearray()
    i = 0
    while i < len(s):
        if s.startswith("\\x", i) and re.fullmatch(r"[0-9A-Fa-f]{2}", s[i + 2:i + 4]):
            out.append(int(s[i + 2:i + 4], 16))
            i += 4
        elif s[i] in CHARS:
            out.append(CHARS[s[i]])
            i += 1
        elif ord(s[i]) < 256:
            out.append(ord(s[i]))
            i += 1
        else:
            raise CompileError(f"character {s[i]!r} has no byte: write it as \\xHH")
    return bytes(out)


def text_bytes(s, append=False):
    if s.startswith("|-"):
        append, s = True, s[2:]
    out = encode_chars(s)
    b = out
    if append:
        b = b"\x7f" + b
    if not 1 <= len(b) <= 15:
        raise CompileError(f"text of {len(b)} bytes: 1 to 15 are possible")
    return bytes([0xF0 + len(b)]) + b


def number_bytes(tok):
    m = re.fullmatch(r"(-?)(\d*\.?\d*)(?:E(-?)(\d*))?", tok)
    if not m or (not m.group(2) and not m.group(4)) or (not m.group(2) and not m.group(3) and m.group(4) is None):
        raise CompileError(f"bad number {tok!r}")
    out = bytearray()
    if m.group(1):
        out.append(0x1C)
    for c in m.group(2):
        out.append(0x1A if c == "." else 0x10 + int(c))
    if m.group(4) is not None:
        out.append(0x1B)
        if m.group(3):
            out.append(0x1C)
        for c in m.group(4):
            out.append(0x10 + int(c))
    return bytes(out)


def compile_line(line, table, xrom=None):
    """Bytes for one line; returns (bytes, is_number)."""
    raw = line.strip().lstrip("\u25c6\u2666 ")     # a label marker printed before LBL
    m = re.fullmatch(r"(\u22a2|\|-)?\s*[\"\u201c\u201f](.*)[\"\u201d]", raw)
    if m:                                           # text: no glyph substitution inside the quotes
        return text_bytes(("|-" if m.group(1) else "") + m.group(2).replace("\u22a2", "|-")), False
    s = normalise(raw)
    if s == "":
        return b"", False
    s = re.sub(r"^(-?[\d.]*)\s*E\s*(-?\d*)$", r"\1E\2", s, flags=re.I)   # printed "1 E3", "5 E-3", " E2", "1 E"
    up = s.upper()
    if up.startswith("BYTES"):
        return bytes(int(x, 16) for x in s.split()[1:]), False
    m = re.fullmatch(r"(\|-)?\s*\"(.*)\"", s)
    if m:
        return text_bytes(m.group(2), bool(m.group(1))), False
    if re.fullmatch(r"-?(\d*\.?\d*)(E-?\d*)?", up) and re.search(r"\d|^\.$", up):
        return number_bytes(up), True
    if up in (".END.", "END"):
        return bytes([0xC0, 0x00, 0x0D]), False
    m = re.fullmatch(r"LBL\s+\"(.*)\"", s, re.I)
    if m:
        name = encode_chars(m.group(1))
        if not 1 <= len(name) <= 7:
            raise CompileError(f"global label {m.group(1)!r}: 1 to 7 characters")
        return bytes([0xC0, 0x00, 0xF1 + len(name), 0x00]) + name, False
    m = re.fullmatch(r"LBL\s+(\w+)", s, re.I)
    if m:
        t = m.group(1)
        if re.fullmatch(r"\d{1,2}", t):
            n = int(t)
            return (bytes([0x01 + n]) if n <= 14 else bytes([0xCF, n])), False
        return bytes([0xCF, register(t)]), False
    m = re.fullmatch(r"(GTO|XEQ)\s+\"(.*)\"", s, re.I)
    if m:
        return bytes([0x1D if m.group(1).upper() == "GTO" else 0x1E]) + text_bytes(m.group(2)), False
    m = re.fullmatch(r"(GTO|XEQ)\s+IND\s+(\w+)", s, re.I)
    if m:
        r = register(m.group(2))
        return bytes([0xAE, r | (0x80 if m.group(1).upper() == "XEQ" else 0)]), False
    m = re.fullmatch(r"(GTO|XEQ)\s+(\w+)", s, re.I)
    if m:
        t = m.group(2)
        if m.group(1).upper() == "GTO" and re.fullmatch(r"\d{1,2}", t) and int(t) <= 14:
            return bytes([0xB1 + int(t), 0x00]), False
        lab = int(t) if re.fullmatch(r"\d{1,2}", t) else register(t)
        return bytes([0xD0 if m.group(1).upper() == "GTO" else 0xE0, 0x00, lab]), False
    m = re.fullmatch(r"XROM\s+(\d+)\s*,\s*(\d+)", s, re.I)
    if m:
        n, f = int(m.group(1)), int(m.group(2))
        if not (0 <= n <= 31 and 0 <= f <= 63):
            raise CompileError("XROM n,m: n 0-31, m 0-63")
        return bytes([0xA0 | (n >> 2), ((n & 3) << 6) | f]), False
    m = re.fullmatch(r"(\S+)\s+(IND\s+)?(\S+)", s)
    if m and m.group(1).upper() in OPERAND:
        name, ind, op = m.group(1).upper(), bool(m.group(2)), m.group(3)
        code = OPERAND[name]
        if not ind and name in SHORT and re.fullmatch(r"\d{1,2}", op) and int(op) <= 15:
            return bytes([SHORT[name] + int(op)]), False
        return bytes([code, register(op, ind, digits=name in ("FIX", "SCI", "ENG", "TONE"))]), False
    if up in table:
        return bytes([table[up]]), False
    if xrom and up in xrom:
        n, f = xrom[up]
        return bytes([0xA0 | (n >> 2), ((n & 3) << 6) | f]), False
    raise CompileError(f"unknown line {line.strip()!r}")


def compile_listing(text, table, xrom=None):
    lines = [l.split(";")[0].rstrip() for l in text.splitlines()]
    lines = strip_steps(lines)
    out = bytearray()
    prev_number = False
    for n, line in enumerate(lines, 1):
        if not line.strip():
            continue
        try:
            b, number = compile_line(line, table, xrom)
        except CompileError as e:
            raise CompileError(f"line {n}: {e}") from None
        if number and prev_number:
            out.append(0x00)                    # NULL separates two adjacent number lines
        out += b
        prev_number = number
    if not out.endswith(bytes([0xC0, 0x00, 0x0D])):
        out += bytes([0xC0, 0x00, 0x0D])        # a program ends at its END
    return bytes(out)


def main(argv):
    args = argv[1:]
    table_path = HERE / "hp41_opcodes.tsv"
    sets = XROM_SETS
    if "--modules" in args:
        i = args.index("--modules")
        sets = tuple(args[i + 1].split(","))
        del args[i:i + 2]
    if "--table" in args:
        i = args.index("--table")
        table_path = args[i + 1]
        del args[i:i + 2]
    if len(args) != 2:
        print(__doc__)
        return 2
    try:
        data = compile_listing(Path(args[0]).read_text(encoding="utf-8"), load_table(table_path),
                               load_xrom(HERE / "hp41_xrom_names.tsv", sets))
    except CompileError as e:
        print(f"{args[0]}: {e}", file=sys.stderr)
        return 1
    Path(args[1]).write_bytes(data)
    print(f"{args[1]}: {len(data)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
