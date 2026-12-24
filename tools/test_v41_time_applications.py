#!/usr/bin/env python3
"""V41 parity: published HP 82182A Time Module applications, headless.

Runs tests/v41_time_applications.c on the 41C and 41CV with V41 R9O's
TIME.MOD and on the 41CX with its built-in Time functions. Each case has a
private working directory; module originals are only read. Missing inputs,
unexpected hashes, sanitizer diagnostics and negative controls that do not
fail their intended oracle assertion are errors, never skips.
See doc/native/v41-time-applications.md.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

TIME_MOD = ("TIME.MOD", "fb05def52a3e042a74d786ab2f3ed4c1edbaa343b7329108853e25ae92a545df")
CASES = ("tone", "catalog", "pastdue", "interrupting", "noninterrupting", "timer", "setaf", "correct")
# 41CV without TIME.MOD: each must fail at its first published oracle.
NEGATIVE = {
    "tone": "fabs(got - want) <= tol",     # 1 SETIME never gives X=1.000000 (p41)
    "setaf": "fabs(got - want) <= tol",    # RCLAF never returns the rounded factor (p59)
    "timer": 'shows("-0.001500")',         # SETSW never sets the stopwatch (p55)
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--models", type=Path, required=True)
    parser.add_argument("--modules", type=Path, required=True, help="directory holding V41 R9O TIME.MOD")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    module = (args.modules / TIME_MOD[0]).resolve()
    hashes = {"binary": digest(args.binary), TIME_MOD[0]: digest(module)}
    if hashes[TIME_MOD[0]] != TIME_MOD[1]:
        raise SystemExit(f"{module}: unexpected SHA256 {hashes[TIME_MOD[0]]}")
    for model in ("41c", "41cv", "41cx"):
        for suffix in ("kml", "ncd"):
            hashes[f"{model}.{suffix}"] = digest(args.models / model / f"{model}.{suffix}")
    runs = [(m, c, False) for m in ("41c", "41cv", "41cx") for c in CASES]
    runs += [("41cv", c, True) for c in NEGATIVE]
    results = []
    for model, case, negative in runs:
        name = f"{model}-{case}" + ("-no-module" if negative else "")
        work = out / name
        work.mkdir()
        mod = "builtin" if negative or model == "41cx" else str(module)
        command = [str(args.binary.resolve()), str((args.models / model / f"{model}.kml").resolve()), case, mod]
        env = dict(os.environ)
        env.pop("NP_CX_CATALOG", None)
        if model == "41cx":
            # The CX ROM's own catalog shows CAT EMPTY after the last deletion
            # (not in the 82182A manual); C/CV must match manual p45 exactly.
            env["NP_CX_CATALOG"] = "1"
        proc = subprocess.run(command, cwd=work, capture_output=True, text=True, timeout=600, env=env)
        log = proc.stdout + proc.stderr
        (work / "output.log").write_text(log)
        sanitizer = any(s in log for s in ("Sanitizer", "runtime error:"))
        if negative:
            fail_lines = [l for l in log.splitlines() if l.startswith("FAIL ")]
            passed = (not sanitizer and proc.returncode == 1 and len(fail_lines) == 1
                      and NEGATIVE[case] in fail_lines[0])
        else:
            passed = not sanitizer and proc.returncode == 0 and f"{case} PASS" in log
        results.append(dict(case=name, passed=passed, returncode=proc.returncode,
                            negative_control=negative, command=command, log=str(work / "output.log")))
        print(f"{'PASS' if passed else 'FAIL'} {name} (exit {proc.returncode})", flush=True)
    report = dict(inputs=hashes, results=results, positive_cases=len(CASES) * 3,
                  negative_controls=len(NEGATIVE),
                  reference="HP 82182A Time Module Owner's Manual rev D (1982) and V41 R9O source; no live V41 run")
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    return 0 if all(r["passed"] for r in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
