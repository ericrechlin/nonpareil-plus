#!/usr/bin/env python3
"""Run published V41-module examples; requires a separately obtained V41 corpus.

Each case has a private working directory. No module original is written.
Missing inputs, unexpected hashes, sanitizer diagnostics, and missing negative
control failures are errors, never skips. See doc/native/v41-examples.md.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

MODULES = {
    "time": ("TIME.MOD", "fb05def52a3e042a74d786ab2f3ed4c1edbaa343b7329108853e25ae92a545df"),
    "advantage": ("ADVANTAGE.MOD", "c494564ab816fdaeefab3adb3b1fa74f2253b678f9e8272589163e7afe0e0763"),
    "hepax": ("HEPAX.MOD", "1d176ee9ba67bab301e06069838d8698241ec1327f92aee9272b0e4b4904cb8b"),
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--models", type=Path, required=True)
    parser.add_argument("--modules", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=False)
    hashes = {"binary": digest(args.binary)}
    for mode, (name, expected) in MODULES.items():
        actual = digest(args.modules / name)
        if actual != expected:
            raise SystemExit(f"{name}: unexpected SHA256 {actual}")
        hashes[name] = actual
    for model in ("41c", "41cv", "41cx"):
        for suffix in ("kml", "ncd"):
            path = args.models / model / f"{model}.{suffix}"
            hashes[f"{model}.{suffix}"] = digest(path)
    results = []
    for model, mode, negative in [
        (model, mode, False)
        for model in ("41c", "41cv", "41cx") for mode in MODULES
    ] + [("41cv", mode, True) for mode in MODULES]:
        name = f"{model}-{mode}" + ("-no-module" if negative else "")
        work = args.output / name
        work.mkdir()
        module = "builtin" if negative or (model == "41cx" and mode == "time") else str(
            (args.modules / MODULES[mode][0]).resolve())
        command = [str(args.binary.resolve()),
                   str((args.models / model / f"{model}.kml").resolve()), mode, module]
        proc = subprocess.run(command, cwd=work, capture_output=True, text=True, timeout=30)
        log = proc.stdout + proc.stderr
        (work / "output.log").write_text(log)
        sanitizer = any(s in log for s in ("Sanitizer", "runtime error:"))
        # Require the intended semantic assertion, not just any nonzero exit.
        expected_failure = "x == expected" if mode != "hepax" else "v == 0x4e204845504158ULL"
        passed = not sanitizer and (
            proc.returncode == 1 and "FAIL " in log and expected_failure in log
            if negative else proc.returncode == 0 and "Published example PASS" in log)
        results.append(dict(case=name, passed=passed, returncode=proc.returncode,
                            negative_control=negative, command=command,
                            log=str(work / "output.log")))
        print(f"{'PASS' if passed else 'FAIL'} {name} (exit {proc.returncode})")
    report = dict(inputs=hashes, results=results,
                  positive_cases=9, negative_controls=3,
                  reference="Published manuals and V41 source; no live V41 run")
    (args.output / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    return 0 if all(r["passed"] for r in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
