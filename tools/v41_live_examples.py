#!/usr/bin/env python3
"""Offline staging and read-only checking of coordinated live V41 examples.

Never launches V41 or connects to a device. A staged plan is NOT a live pass.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import xml.etree.ElementTree as ET

from test_v41_examples import MODULES

MODELS = {"41c": "NUT-C.MOD", "41cv": "NUT-CV.MOD", "41cx": "NUT-CX.MOD"}
RAW = bytes([0xc0, 0, 0xf4, 0]) + b"TST" + bytes([0xfc]) + b"PRG IN HEPAX" + bytes([0x7e, 0xc0, 0, 0x0d])
EDITED = RAW[:-3] + bytes([0x89, 0xfa]) + b"EDITED PRG" + bytes([0x7e, 0x86, 0xc0, 0, 0x0d])


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def checkpoint(name, instructions, ram=None, display=None):
    item = dict(name=name, instructions=instructions, ram=ram or {})
    if display is not None:
        item["display"] = display
    return item


def cases():
    x = lambda word: {"003": word}
    alpha = {"005": "4e204845504158", "006": "00005052472049", "007": "00000000000000", "008": "00000000000000"}
    edited = {"005": "54454420505247", "006": "00000000454449", "007": "00000000000000", "008": "00000000000000"}
    return {
        "advantage": [
            checkpoint("hex", "XEQ HEXIN; FA407; ENTER", x("01025031000006")),
            checkpoint("rotate", "6; XEQ ROTXY", x("04697780640008")),
            checkpoint("sum", "XEQ BININ; 100100; + (do not insert ENTER)", x("04697781000008")),
            checkpoint("and", "25; XEQ AND", x("01600000000001")),
            checkpoint("octal", "XEQ OCTVIEW", x("01600000000001"), "20 O"),
        ],
        "time": [
            checkpoint("days", "XEQ MDY; 5.211927; ENTER; 10.041958; XEQ DDAYS", x("01145900000004")),
            checkpoint("weekday", "7.311981; XEQ DOW", x("05000000000000"), "FRI"),
            checkpoint("stopped", "Backspace; XEQ STOPSW; 1.234567; XEQ SETSW; XEQ RCLSW", x("01234567000000")),
        ],
        "hepax": [
            checkpoint("stored", "After MEMORY LOST: Backspace; ON; ON. File > Get User Code: published-tst.raw. ALPHA TST ALPHA; XEQ HSAVEP; XEQ CLP; ALPHA TST ALPHA; XEQ CLA; XEQ TST", alpha, "PRG IN HEPAX"),
            checkpoint("restored", "Save the private case LOD and its modified MOD sidecars. Close only the owned instance. Reopen that saved LOD in the same private case directory. XEQ CLA; XEQ TST", alpha, "PRG IN HEPAX"),
            checkpoint("edited", "File > Get User Code: published-edited.raw. ALPHA TST ALPHA; XEQ HSAVEP; XEQ CLP; ALPHA TST ALPHA; XEQ CLA; XEQ TST; wait for PSE and BEEP to finish", edited, "EDITED PRG"),
            checkpoint("private", "ALPHA TST ALPHA; XEQ PRIVATE; XEQ COPY; ALPHA TST ALPHA", display="PRIVATE"),
            checkpoint("private-run", "Backspace; XEQ CLA; XEQ TST; wait for PSE and BEEP to finish", edited, "EDITED PRG"),
            checkpoint("purged", "ALPHA TST ALPHA; XEQ HPURFL; XEQ CLA; XEQ TST", display="NONEXISTENT"),
        ],
    }


def read_lod(path):
    """Read V41 HP41File.cpp::Save RAM lines directly, not via native import."""
    result = {}
    for line in path.read_text(encoding="latin1").splitlines():
        fields = line.split(";", 1)[0].split()
        if not fields or fields[0].upper() != ":RAM":
            continue
        if len(fields) != 9 or not re.fullmatch(r"[0-9a-fA-F]{1,3}", fields[1]):
            raise ValueError("malformed RAM record")
        address = int(fields[1], 16)
        if address > 0x3ff or address in result:
            raise ValueError("out-of-range or duplicate RAM address")
        if any(not re.fullmatch(r"[0-9a-fA-F]{2}", byte) for byte in fields[2:]):
            raise ValueError("RAM record requires seven hexadecimal bytes")
        result[address] = "".join(fields[2:]).lower()
    if not result:
        raise ValueError("no V41 RAM records")
    return result


def compare(item, lod, clipboard=None, catalog=None):
    ram = read_lod(lod)
    errors = []
    for address, expected in item["ram"].items():
        actual = ram.get(int(address, 16))
        if actual != expected:
            errors.append(f"RAM {address}: expected {expected}, got {actual}")
    if "display" in item:
        if clipboard is None or not clipboard.is_file():
            errors.append("missing V41 clipboard text")
        elif clipboard.read_text(encoding="utf-8-sig").strip(" \r\n") != item["display"]:
            errors.append("V41 clipboard text differs (only edge spaces/newlines ignored)")
    if item.get("catalog_empty"):
        try:
            observed = json.loads(catalog.read_text()) if catalog else None
            if not isinstance(observed, dict) or observed.get("items") != []:
                errors.append("reference main-memory program catalog is not empty")
        except (OSError, ValueError):
            errors.append("missing or invalid reference program catalog capture")
    return errors


def prepare(modules, output):
    output.mkdir(parents=True, exist_ok=False)
    hashes = {}
    for filename in set(MODELS.values()) | {v[0] for v in MODULES.values()}:
        hashes[filename] = sha(modules / filename)
    for filename, expected in MODULES.values():
        if hashes[filename] != expected:
            raise ValueError(f"unexpected application module hash: {filename}")
    plan = dict(status="OFFLINE_PREPARED_NOT_EXECUTED", inputs=hashes, cases=[])
    for model, os_rom in MODELS.items():
        for mode, steps in cases().items():
            if mode == "hepax":
                steps = [dict(item, catalog_empty=True) for item in steps]
            name = f"{model}-{mode}"
            directory = output / name
            directory.mkdir()
            (directory / "MOD").mkdir()
            names = [os_rom]
            if not (model == "41cx" and mode == "time"):
                names.append(MODULES[mode][0])
            for filename in names:
                shutil.copyfile(modules / filename, directory / "MOD" / filename)
            (directory / "start.lod").write_text(
                "".join(f"$MODULE {Path(n).stem}\n" for n in names), encoding="ascii")
            (directory / "published-tst.raw").write_bytes(RAW)
            (directory / "published-edited.raw").write_bytes(EDITED)
            (directory / "capture").mkdir()
            plan["cases"].append(dict(name=name, model=model, mode=mode, checkpoints=steps))
    (output / "plan.json").write_text(json.dumps(plan, indent=2) + "\n")
    print(f"Prepared {len(plan['cases'])} cases offline; no live evidence or PASS claim.")


def check(plan_path, selected=None):
    plan = json.loads(plan_path.read_text())
    results = []
    names = {c["name"] for c in plan["cases"]}
    expected_names = {f"{model}-{mode}" for model in MODELS for mode in MODULES}
    if names != expected_names or len(plan["cases"]) != len(expected_names):
        raise ValueError("plan must contain exactly the nine prepared cases")
    for case in plan["cases"]:
        expected = cases()[case["mode"]]
        if case["mode"] == "hepax":
            expected = [dict(item, catalog_empty=True) for item in expected]
        if case["checkpoints"] != expected or case["name"] != f"{case['model']}-{case['mode']}":
            raise ValueError("checkpoint manifest differs from the published fixture oracles")
    if selected and not set(selected) <= names:
        raise ValueError("unknown case selection")
    for case in plan["cases"]:
        if selected and case["name"] not in selected:
            continue
        for item in case["checkpoints"]:
            base = plan_path.parent / case["name"] / "capture" / item["name"]
            try:
                errors = compare(item, base.with_suffix(".lod"), base.with_suffix(".txt"), base.with_suffix(".catalog.json"))
            except (OSError, ValueError) as exc:
                errors = [str(exc)]
            results.append(dict(case=case["name"], checkpoint=item["name"], errors=errors))
            print(f"{'MISMATCH/MISSING' if errors else 'MATCH'} {case['name']}/{item['name']}: {'; '.join(errors)}")
    # Output only: this command never modifies reference artifacts or plan.
    print(json.dumps(dict(status="SNAPSHOT_COMPARISON_ONLY", results=results), indent=2))
    return int(not results or any(r["errors"] for r in results))


def rom_identity(models, modules):
    """Compare actual NCD words with original reference MOD1 ROM pages."""
    report = {}
    for model, filename in MODELS.items():
        ncd = models / model / (model + ".ncd")
        native = {}
        for memory in ET.parse(ncd).findall(".//memory"):
            if memory.get("addr_space") != "inst":
                continue
            for bank in memory.get("banks").split(","):
                for loc in memory.findall("loc"):
                    native[int(bank, 0), int(loc.get("addr"), 0)] = int(loc.get("data"), 0)
        blob = (modules / filename).read_bytes()
        if len(blob) < 729 or blob[:5] != b"MOD1\0" or len(blob) != 729 + 5188 * blob[696]:
            raise ValueError("expected complete MOD1 OS module")
        reference, pages = {}, []
        for i in range(blob[696]):
            page = blob[729+i*5188:729+(i+1)*5188]
            address, bank = page[29] * 4096, page[31] - 1
            if page[29] > 15 or not 0 <= bank < 4 or page[33]:
                raise ValueError("expected fixed ROM page")
            pages.append(dict(name=page[:20].split(b"\0")[0].decode("latin1"),
                              page=page[29], bank=bank))
            for j in range(1024):
                packed = int.from_bytes(page[36+j*5:41+j*5], "little")
                for k in range(4):
                    key = bank, address + j*4+k
                    if key in reference:
                        raise ValueError("duplicate reference ROM word")
                    reference[key] = (packed >> (10*k)) & 1023
        differences = [dict(bank=k[0], address=f"{k[1]:04x}",
                            native=native.get(k), reference=reference.get(k))
                       for k in sorted(native.keys() | reference.keys())
                       if native.get(k) != reference.get(k)]
        report[model] = dict(reference_module=filename, module_sha256=sha(modules / filename),
                             ncd_sha256=sha(ncd), pages=pages, native_words=len(native),
                             reference_words=len(reference), differences=differences)
    print(json.dumps(report, indent=2))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("prepare")
    p.add_argument("--modules", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p = sub.add_parser("check")
    p.add_argument("plan", type=Path)
    p.add_argument("--cases", nargs="+")
    p = sub.add_parser("rom-identity")
    p.add_argument("--models", type=Path, required=True)
    p.add_argument("--modules", type=Path, required=True)
    args = parser.parse_args()
    if args.command == "rom-identity":
        rom_identity(args.models, args.modules)
        return 0
    if args.command == "prepare":
        prepare(args.modules, args.output)
        return 0
    return check(args.plan, args.cases)


if __name__ == "__main__":
    raise SystemExit(main())
