#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HEPAX memory modules (HEP-MEM 8K, HEP-2MEM 16K) with the real HEPAX ROM.

Runs tests/hepax_memory.c on the 41C, 41CV and 41CX with the bundled MOD files
(hash-checked; nothing is modified). Each model gets a private working
directory. See doc/native/v41-hepax-memory.md.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess

MODULES = {
    "HEPAX.MOD": "1d176ee9ba67bab301e06069838d8698241ec1327f92aee9272b0e4b4904cb8b",
    "HEP-MEM.MOD": "7b57a529437b64d210b94ab43c3e663b93ce572240ce7578bd6fe2a99fef0dcb",
    "HEP-2MEM.MOD": "2154b885cc03aac5640600a6c9b0927384de6db349138111ef809450f277a223",
    "HepaxAdv.mod": "7b80c523b9111c8caf0db0a88edfdc6a0b9e36778b7dc63fd0eba838a716a819",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--models", type=Path, required=True, help="build/all-calculators")
    parser.add_argument("--modules", type=Path, required=True, help="prepared HP-41 modules directory")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    failures = []
    for name, want in MODULES.items():
        got = hashlib.sha256((args.modules / name).read_bytes()).hexdigest()
        ok = got == want
        print(("PASS" if ok else "FAIL") + " sha256 " + name)
        if not ok:
            failures.append(name)
    for model in ("41c", "41cv", "41cx"):
        work = args.output / model
        work.mkdir(parents=True, exist_ok=True)
        run = subprocess.run([str(args.binary), str((args.models / model / (model + ".kml")).resolve()),
                              str(args.modules.resolve()), str(work.resolve())],
                             capture_output=True, text=True, timeout=900)
        (work / "run.log").write_text(run.stderr + run.stdout)
        ok = run.returncode == 0 and "checks PASS" in run.stdout
        print(("PASS " if ok else "FAIL ") + model + ": " + run.stdout.strip().splitlines()[-1]
              if run.stdout.strip() else model + ": no output")
        if not ok:
            failures.append(model)
            print(run.stderr[-1500:])
    print("%d failed" % len(failures))
    raise SystemExit(bool(failures))


if __name__ == "__main__":
    main()
