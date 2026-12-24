#!/usr/bin/env python3
"""V41 parity: published HP 82180A X-Functions/X-Memory applications.

Runs tests/v41_xmemory_applications.c on the 41C/CV with V41 R9O EXT-FUNS.MOD
and on the 41CX (built-in X-Functions), each with two EXT-MEM.MOD (82181A)
modules as the manual's figures assume (p24). Each case has a private working
directory; module originals are only read. Missing inputs, unexpected hashes,
sanitizer diagnostics and negative controls that do not fail their intended
published oracle are errors, never skips. See doc/native/v41-xmemory-applications.md.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

MODULES = {
    "EXT-FUNS.MOD": "af35b78af3918c2dab031a05866f9ea1536708ddb67536ce62315668aafef135",
    "EXT-MEM.MOD": "3653603a71b8f1d14b9038ee88d18b9be23f1b7b3848a4113fd27b954ef30b56",
}
CASES = ("sequence", "saver", "chksum")
# (case, omit, oracle label the 41CV must fail at)
NEGATIVE = [
    ("sequence", "EXT-FUNS.MOD", "p21 1187 SAVEX"),          # no SAVEX: Sigma+ stays statistics
    ("sequence", "EXT-MEM.MOD", "p24 EMDIR free registers"),  # 124 registers, not 600
    ("saver", "EXT-FUNS.MOD", "p21 1187 SAVEX"),
]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--models", type=Path, required=True)
    parser.add_argument("--modules", type=Path, required=True, help="V41 R9O MOD directory")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    hashes = {"binary": digest(args.binary)}
    for name, expected in MODULES.items():
        hashes[name] = digest(args.modules / name)
        if hashes[name] != expected:
            raise SystemExit(f"{name}: unexpected SHA256 {hashes[name]}")
    for model in ("41c", "41cv", "41cx"):
        for suffix in ("kml", "ncd"):
            hashes[f"{model}.{suffix}"] = digest(args.models / model / f"{model}.{suffix}")
    funs = str((args.modules / "EXT-FUNS.MOD").resolve())
    mem = str((args.modules / "EXT-MEM.MOD").resolve())
    runs = [(m, c, None, None) for m in ("41c", "41cv", "41cx") for c in CASES]
    runs += [("41cv", c, omit, label) for c, omit, label in NEGATIVE]
    results = []
    for model, case, omit, label in runs:
        name = f"{model}-{case}" + (f"-no-{omit.split('.')[0].lower()}" if omit else "")
        work = out / name
        work.mkdir()
        f = "builtin" if model == "41cx" or omit == "EXT-FUNS.MOD" else funs
        m = "none" if omit == "EXT-MEM.MOD" else mem
        command = [str(args.binary.resolve()), str((args.models / model / f"{model}.kml").resolve()), case, f, m]
        proc = subprocess.run(command, cwd=work, capture_output=True, text=True, timeout=1800)
        log = proc.stdout + proc.stderr
        (work / "output.log").write_text(log)
        sanitizer = any(s in log for s in ("Sanitizer", "runtime error:"))
        if omit:
            lines = log.splitlines()
            fails = [i for i, l in enumerate(lines) if l.startswith("FAIL ")]
            before = [l for l in lines[:fails[0]] if " X=" in l or "ALPHA=[" in l] if fails else []
            passed = (not sanitizer and proc.returncode == 1 and len(fails) == 1
                      and bool(before) and label in before[-1])
        else:
            passed = not sanitizer and proc.returncode == 0 and f"{case} PASS" in log
        results.append(dict(case=name, passed=passed, returncode=proc.returncode,
                            negative_control=bool(omit), expected_failure=label,
                            command=command, log=str(work / "output.log")))
        print(f"{'PASS' if passed else 'FAIL'} {name} (exit {proc.returncode})", flush=True)
    report = dict(inputs=hashes, results=results, positive_cases=len(CASES) * 3,
                  negative_controls=len(NEGATIVE),
                  reference="HP 82180A Extended Functions/Memory Owner's Manual; no live V41 run")
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    return 0 if all(r["passed"] for r in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
