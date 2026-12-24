#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""V41 parity: HP-IL mass storage through the virtual TCP loop.

Runs tests/hpil_mass_storage.c (real 82160A HP-IL ROM on a 41CX, headless
HP9114B LIF disc peer over Nonpareil's TCP link), then validates the LIF image
it wrote offline:

* an independent parser here checks the volume header, the directory and the
  file contents (SDATA registers decoded from their BCD form, PGM41 bytes);
* with --lifutils, Joachim Siebold's lifutils (lifstat, lifdir, lifget,
  sdata, decomp41) must accept the image and give the same contents.

See doc/native/v41-hpil-mass-storage.md.
"""
import argparse
import hashlib
import struct
import subprocess
from pathlib import Path

HPIL_MOD_SHA256 = "bc8b4d10c323709ebbeb5ff0bcce6e45c4e6ad7893e115509793d201cc4044c7"
REGISTERS = [1.5, -2.0, 3e10, 4.0, 5.0, 0.0, 0.0, 0.0, 0.0, 0.0]
FAILURES = []


def check(name, ok, detail=""):
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else ": " + str(detail)))
    if not ok:
        FAILURES.append(name)


def be(data, offset, size):
    return int.from_bytes(data[offset:offset + size], "big")


def register_value(raw):
    """SDATA record (HP-71 real format, as documented in lifutils sdata.c and
    the HP-71 Software IDS 11.2.4.2): nibbles 0-2 are the exponent digits in
    the order middle, low, high; the low nibble of byte 1 is the sign (0/9);
    bytes 7..2 hold the 12-digit mantissa, most significant byte last."""
    middle, low, high = raw[0] >> 4, raw[0] & 15, raw[1] >> 4
    sign = raw[1] & 15
    exponent = high * 100 + middle * 10 + low
    if exponent >= 500:
        exponent -= 1000
    digits = "".join("%02X" % b for b in reversed(raw[2:8]))
    value = int(digits) / 1e11 * 10 ** exponent
    return -value if sign == 9 else value


def parse_lif(image):
    header = image[:256]
    volume = {
        "magic": be(header, 0, 2),
        "label": header[2:8].decode("ascii", "replace"),
        "dir_start": be(header, 8, 4),
        "lif_id": be(header, 12, 2),
        "dir_length": be(header, 16, 4),
        "version": be(header, 20, 2),
        "tracks": be(header, 24, 4),
        "surfaces": be(header, 28, 4),
        "blocks": be(header, 32, 4),
    }
    files = []
    start = volume["dir_start"] * 256
    for i in range(volume["dir_length"] * 8):
        e = image[start + 32 * i:start + 32 * i + 32]
        ftype = be(e, 10, 2)
        if ftype == 0xFFFF:
            break
        if ftype == 0:
            continue
        files.append({
            "name": e[0:10].decode("ascii").rstrip(),
            "type": ftype,
            "start": be(e, 12, 4),
            "sectors": be(e, 16, 4),
            "implementation": e[26:32].hex().upper(),
        })
    return volume, files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--kml", type=Path, required=True)
    parser.add_argument("--module", type=Path, required=True, help="V41 R9O HPIL.MOD")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--lifutils", type=Path, help="lifutils executable (optional cross-check)")
    args = parser.parse_args()
    check("hpil-mod-sha256", hashlib.sha256(args.module.read_bytes()).hexdigest() == HPIL_MOD_SHA256)
    args.output.mkdir(parents=True, exist_ok=True)
    run = subprocess.run([str(args.binary), str(args.kml), str(args.module), str(args.output)],
                         capture_output=True, text=True, timeout=900)
    (args.output / "calculator.log").write_text(run.stderr + run.stdout)
    check("calculator-run", run.returncode == 0 and "hpil mass storage: PASS" in run.stdout,
          run.stderr[-800:])
    if run.returncode:
        raise SystemExit(1)
    image = (args.output / "hpil-disc.lif").read_bytes()
    volume, files = parse_lif(image)
    check("volume-header", volume["magic"] == 0x8000 and volume["lif_id"] == 0x1000
          and volume["version"] == 1, volume)
    check("medium-hp9114b", (volume["tracks"], volume["surfaces"], volume["blocks"]) == (77, 2, 16), volume)
    check("directory-64-entries", volume["dir_start"] == 2 and volume["dir_length"] * 8 >= 64, volume)
    names = [(f["name"], f["type"]) for f in files]
    check("directory-files", names == [("DATA", 0xE0D0), ("AB", 0xE080)], files)
    end_of_dir = volume["dir_start"] + volume["dir_length"]
    spans = sorted((f["start"], f["start"] + f["sectors"]) for f in files)
    check("files-after-directory-no-overlap",
          all(s >= end_of_dir for s, _ in spans)
          and all(a[1] <= b[0] for a, b in zip(spans, spans[1:]))
          and spans[-1][1] <= 77 * 2 * 16, spans)
    data = next(f for f in files if f["name"] == "DATA")
    raw = image[data["start"] * 256:data["start"] * 256 + 80]
    values = [register_value(raw[8 * i:8 * i + 8]) for i in range(10)]
    check("sdata-implementation-10-registers", data["implementation"] == "8001000A0020", data)
    check("sdata-registers", all(abs(a - b) <= 1e-9 * max(1, abs(b)) for a, b in zip(values, REGISTERS)), values)
    prog = next(f for f in files if f["name"] == "AB")
    length = int(prog["implementation"][4:8], 16) + 1      # program bytes + checksum byte
    code = image[prog["start"] * 256:prog["start"] * 256 + length]
    check("pgm41-global-label-AB", code[:6] == bytes.fromhex("C000F3004142"), code.hex())
    check("pgm41-body-2-times", bytes.fromhex("1242") in code, code.hex())
    sent = (args.output / "header-as-sent.bin").read_bytes()
    print("header as sent by the HP-41 ROM: tracks/surfaces/blocks %d/%d/%d, version %04X, label %r"
          % (be(sent, 24, 4), be(sent, 28, 4), be(sent, 32, 4), be(sent, 20, 2), sent[2:8]))
    log = (args.output / "calculator.log").read_text()
    check("paced-dir-completes", "paced DIR:" in log, log[-400:])

    if args.lifutils:
        def lu(*a, data_in=None):
            r = subprocess.run([str(args.lifutils), *map(str, a)], input=data_in,
                               capture_output=True, timeout=60)
            return r.returncode, r.stdout.decode("latin-1") + r.stderr.decode("latin-1")
        lif = args.output / "hpil-disc.lif"
        code_, text = lu("lifstat", lif)
        (args.output / "lifstat.txt").write_text(text)
        check("lifutils-lifstat", code_ == 0 and "Tracks: 77 Surfaces: 2 Blocks per Track: 16" in text, text)
        code_, text = lu("lifdir", lif)
        (args.output / "lifdir.txt").write_text(text)
        # lifdir returns RETURN_ERROR (1) on success too (lifdir.c, end of main).
        check("lifutils-lifdir", code_ in (0, 1) and "DATA" in text and "SDATA" in text
              and "AB" in text and "PGM41" in text and "2 files" in text, text)
        for name in ("DATA", "AB"):
            r = subprocess.run([str(args.lifutils), "lifget", "-r", str(lif), name,
                                str(args.output / (name + ".raw"))], capture_output=True, timeout=60)
            check("lifutils-lifget-" + name, r.returncode == 0, r.stderr)
        code_, text = lu("sdata", data_in=(args.output / "DATA.raw").read_bytes())
        (args.output / "sdata.txt").write_text(text)
        want = ["+1.500000000E+0", "-2.000000000E+0", "+3.000000000E+10", "+4.000000000E+0", "+5.000000000E+0"]
        check("lifutils-sdata", text.split()[:5] == want, text)
        code_, text = lu("decomp41", data_in=(args.output / "AB.raw").read_bytes())
        (args.output / "decomp41.txt").write_text(text)
        check("lifutils-decomp41", [l.strip() for l in text.strip().splitlines()] == ['LBL "AB"', "2", "*", ".END."], text)

    print("%d failed" % len(FAILURES))
    raise SystemExit(bool(FAILURES))


if __name__ == "__main__":
    main()
