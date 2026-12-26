#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the Windows executable in an isolated Wine prefix with prepared calculators."""
import os
import subprocess
import sys
import tempfile

exe, faces = sys.argv[1:]
if os.path.isabs(faces):
    # CTest gives us a host path. This also initializes its private Wine
    # prefix before the short timeout on each calculator command.
    faces = subprocess.check_output(["wine", "winepath", "-w", faces], text=True, timeout=90).strip()
cmd = ["wine", exe, "/faceplates", faces]
failures = 0

def check(ok, label, info):
    global failures
    if not ok:
        failures += 1
    print("PASS" if ok else "FAIL", label, str(info)[:180], flush=True)

def run(args, files=False):
    with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err:
        try:
            p = subprocess.run(cmd + args, stdout=out if files else subprocess.PIPE,
                               stderr=err if files else subprocess.PIPE, timeout=5)
        except subprocess.TimeoutExpired:
            return None, b"", b""
        if not files:
            return p.returncode, p.stdout, p.stderr
        out.seek(0)
        err.seek(0)
        return p.returncode, out.read(), err.read()

for files in (False, True):
    label = "files" if files else "pipes"
    result = run(["15c", "/keys", "2 ENTER 3 +", "/show"], files)
    code, out, err = result
    check(code == 0 and out.strip() == b"5.0000" and out.endswith(b"\n") and not err, "stdout " + label, result)
    result = run(["café", "/show"], files)
    code, out, err = result
    check(code == 2 and not out and "café".encode() in err, "stderr " + label, result)

# Even if conversion fails before /keys is encountered, a script must never get a window.
for label, args in [("count", ["15c"] * 70), ("length", ["a" * 5000]), ("encoding", ["☃"])]:
    result = run(args + ["/keys", "1"])
    check(result[0] == 2 and result[2], label, result)

for model, option, value in [
        ("15c", "/timeout", "10abc"), ("15c", "/timeout", "99999999999"),
        ("25", "/switch", "256=1"), ("25", "/switch", "1=257"),
        ("15c", "/keys", "k4294967333"), ("15c", "/keys", "k99999999999"),
        ("41cv", "/mod", "TIME.MOD:4294967297"), ("41cv", "/mod", "TIME.MOD:99999999999")]:
    result = run([model, option, value, "/show"])
    check(result[0] == 2 and result[2], option + " " + value, result)

result = run(["/help", "/keys", "1"])
check(result[0] == 0 and b"--program" in result[1] and b"--switch" in result[1], "help", result)
sys.exit(bool(failures))
