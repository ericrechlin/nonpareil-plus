#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run every HP-41 pac example folder (pacs/pacs-hp41-applications/<pac>) through
np-program-loader-test, a few at a time, and name each failing script.

usage: run_hp41_pacs.py <np-program-loader-test> <calculators-dir> <pacs-dir> [--jobs N] [pac ...]

Exit status 0 when every script of every folder passes; otherwise 1, after
printing one line per failing folder or script (and its FAIL lines).
"""
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def run_one(loader, calculators, folder):
    p = subprocess.run([loader, calculators, "--listings", str(folder)],
                       capture_output=True, text=True, errors="replace")
    out = p.stdout + p.stderr
    # Each script ends with "<name>.script N of M checks passed." or "FAIL: <name>.script ...".
    failing = sorted(set(re.findall(r"^FAIL: (.+?\.script)", out, re.M)))
    scripts = len(re.findall(r"\.script\s+\d+ of \d+ checks passed", out))
    return folder.name, p.returncode, failing, scripts, out


def main(argv):
    jobs, names, pos = 4, [], []
    it = iter(argv[1:])
    for a in it:
        if a == "--jobs":
            jobs = int(next(it))
        else:
            pos.append(a)
    if len(pos) < 3:
        print(__doc__)
        return 2
    loader, calculators, root = pos[0], pos[1], Path(pos[2])
    names = pos[3:]
    folders = [root / n for n in names] if names else \
        sorted(d for d in root.iterdir() if d.is_dir())
    bad = 0
    total = 0
    with ThreadPoolExecutor(max_workers=jobs) as ex:
        for name, code, failing, scripts, out in ex.map(
                lambda f: run_one(loader, calculators, f), folders):
            total += scripts
            if code or failing or not scripts:
                bad += 1
                print(f"FAIL {name}: exit {code}; {scripts} script(s) run")
                for s in failing:
                    print(f"  failing script: {s}")
                print("\n".join(l for l in out.splitlines() if l.startswith("FAIL")))
            else:
                print(f"ok   {name}: {scripts} script(s)")
    print(f"{len(folders)} pac(s), {total} script(s) run, {bad} failing pac(s)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
