#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent compile of a mnemonic listing: key it into an emulated 41CV.

The calculator's own keyboard entry (tests/hp41_keyed.c) compiles each line
into program memory; the exported RAW program is compared byte for byte with
tools/hp41_raw_compile.py's output. Jump offsets (the middle byte of a local
GTO/XEQ) are normalised by the import, and NULL padding is the calculator's
own, so both are ignored. A line the keyed path cannot express (symbols that
have no ALPHA key, BYTES, XROM) is reported as skipped.

usage: hp41_raw_keyed.py <np-hp41-keyed> <41cv.kml> <listing.txt> <program.raw> [module.mod ...]
Exit status 0 when every comparable line agrees.
"""
import re
import subprocess
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from hp41_raw_compile import compile_line, load_table, load_xrom, normalise, strip_steps, HERE

SHIFT, XEQ, STO, RCL, ALPHA, CHS, EEX = 31, 32, 33, 34, 4, 42, 43


def keys_for(line, table=None, xrom=None):
    """Key steps for np-hp41-keyed, or None when not keyable."""
    s = normalise(line.strip())
    up = s.upper()
    if "SIGMA" in up:
        return None                  # the sigma functions (Σ+, ΣREG) have no letters to type
    if xrom and up in xrom and not (table and up in table):
        return None                  # a module function: checked by the ROM listing (XROM n,m)
    if re.fullmatch(r"[A-Z]+[0-9][A-Z0-9]*", up) and (not table or up in table or (xrom and up in xrom)):
        return None                  # digits typed in ALPHA come out as letters
    if up.startswith(("BYTES", "XROM")) or up in ("END", ".END."):
        return None
    m = re.fullmatch(r'(LBL|GTO|XEQ)\s+"([A-Z0-9]{1,7})"', up)
    if m and re.search(r"\d|[a-z]", s.split('"', 1)[1]):
        return None                  # digits and lower case typed in ALPHA come out as letters/capitals
    if m:
        k = {"LBL": [f"k{SHIFT}", f"k{STO}"], "GTO": [f"k{SHIFT}", f"k{RCL}"], "XEQ": [f"k{XEQ}"]}[m.group(1)]
        return k + [f"k{ALPHA}", f"t{m.group(2)}", f"k{ALPHA}"]
    m = re.fullmatch(r"(LBL|GTO|XEQ)\s+(\d{1,2})", up)
    if m:
        k = {"LBL": [f"k{SHIFT}", f"k{STO}"], "GTO": [f"k{SHIFT}", f"k{RCL}"], "XEQ": [f"k{XEQ}"]}[m.group(1)]
        return k + [f"t{int(m.group(2)):02d}"]
    if re.fullmatch(r'(\|-)?"(.*)"', s) and re.search(r"[a-z0-9]", s.split('"', 1)[1]):
        return None                  # lower case and digits typed in ALPHA come out as capitals/letters
    m = re.fullmatch(r'(\|-)?"([A-Z0-9 ]{1,15})"', up)
    if m and not m.group(1):
        return [f"k{ALPHA}", f"t{m.group(2)}", f"k{ALPHA}"]
    if re.fullmatch(r"-?\d*\.?\d*(E-?\d+)?", up) and re.search(r"\d", up):
        mm = re.fullmatch(r"(-?)(\d*\.?\d*)(?:E(-?)(\d+))?", up)
        if not mm.group(2):
            return None              # no mantissa: EEX first keys 1E, so the book's E2 is not keyable
        out = []
        if mm.group(1):
            out += ["k42"]
        out.append("t" + mm.group(2))
        if mm.group(4) is not None:
            out += [f"k{EEX}"] + (["k42"] if mm.group(3) else []) + ["t" + mm.group(4)]
        # the sign key after the digits changes the sign of the mantissa
        if mm.group(1):
            out = out[1:]
            out.insert(1 if len(out) > 1 else len(out), "k42") if False else None
            out = ["t" + mm.group(2), "k42"] + out[1:]
        return out
    m = re.fullmatch(r"([A-Z+*/\-<>=?^#]+)\s+(IND\s+)?([0-9A-Z]{1,2})?", up)
    if m and m.group(1) not in ("GTO", "XEQ"):
        name = m.group(1)
        if not re.fullmatch(r"[A-Z0-9?]+", name):
            return None
        if m.group(2) or (m.group(3) and not m.group(3).isdigit()):
            return None
        return [f"k{XEQ}", f"k{ALPHA}", f"t{name}", f"k{ALPHA}"] + ([f"t{int(m.group(3)):02d}"] if m.group(3) and name not in ("FIX", "SCI", "ENG", "TONE") else ([f"t{m.group(3)}"] if m.group(3) else []))
    if re.fullmatch(r"[A-Z0-9?]+", up):
        return [f"k{XEQ}", f"k{ALPHA}", f"t{up}", f"k{ALPHA}"]
    return None


def strip_pad(raw):
    """Drop NULL padding and local jump-offset bytes so listings compare structurally."""
    out = bytearray()
    i = 0
    while i < len(raw):
        b = raw[i]
        if b == 0x00:
            i += 1
            continue
        if 0xB1 <= b <= 0xBF:
            out += bytes([b, 0]); i += 2; continue
        if b in range(0xD0, 0xF0) :
            out += bytes([b, 0, raw[i + 2]]); i += 3; continue
        if b >= 0xF0:
            n = b & 0x0F
            out += raw[i:i + 1 + n]; i += 1 + n; continue
        if 0xC0 <= b <= 0xCD:
            # global LBL (third byte Fn: n bytes follow) or END; the header's low nibble and
            # second byte are link data the import recomputes
            n = (raw[i + 2] & 0x0F) if raw[i + 2] >= 0xF0 else 0
            out += bytes([0xC0, 0, raw[i + 2]]) + raw[i + 3:i + 3 + n]
            i += 3 + n
            continue
        if b >= 0x90 and b <= 0xCF:
            out += raw[i:i + 2]; i += 2; continue
        out.append(b); i += 1
    return bytes(out)


def key_program(*command):
    return subprocess.run(command, capture_output=True, text=True, check=True).stdout.strip()


def main(tool, kml, listing, raw, *modules, key=key_program, emit=print):
    lines = [l.split(";")[0].rstrip() for l in Path(listing).read_text(encoding="utf-8").splitlines()]
    lines = [l.strip() for l in strip_steps(lines) if l.strip()]
    table = load_table(HERE / "hp41_opcodes.tsv")
    xrom = load_xrom(HERE / "hp41_xrom_names.tsv")
    bad = skipped = checked = 0
    # An initial label and trailing step make the isolated instruction exportable.
    prefix = [f"k{SHIFT}", f"k{STO}", f"k{ALPHA}", "tZZ", f"k{ALPHA}"]
    command = [str(tool), str(kml)] + ["M" + m for m in modules] + prefix
    for i, line in enumerate(lines, 1):
        steps = keys_for(line, table, xrom)
        # a trailing ENTER closes a number (a trailing digit would run into a long one)
        is_num = bool(re.fullmatch(r"-?\d*\.?\d*(E-?\d+)?", normalise(line.strip()).upper().replace(' ', '')) and re.search(r'\d', line))
        if steps is None:
            skipped += 1
            continue
        # key the line alone, from empty memory; numbers need a neighbour-free start
        try:
            got = key(*command, *steps, "r1", "k41" if is_num else "t1")
        except subprocess.CalledProcessError:
            emit(f"line {i}: {line!r}: the calculator took no program from keys {steps}")
            bad += 1
            continue
        expect = bytes([0xC0, 0x00, 0xF3, 0x00, 0x5A, 0x5A]) + compile_line(line, table, xrom)[0] + bytes([0x83 if is_num else 0x11])
        a, b = strip_pad(bytes.fromhex(got)), strip_pad(expect + bytes([0xC0, 0x00, 0x0D]))
        a_end = a[:-3] if a.endswith(bytes([0xC0, 0x00, 0x0D])) else a
        b_end = b[:-3]
        checked += 1
        if a_end != b_end:
            bad += 1
            emit(f"line {i}: {line!r}: keyed {a_end.hex()} compiled {b_end.hex()}")
    emit(f"{checked} line(s) keyed and compared, {skipped} skipped, {bad} mismatch(es)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
