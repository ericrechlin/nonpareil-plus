#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Qt front end's command line: a calculator by name, by alias, by .kml path; an unknown name; --help names the calculators.
Usage: cli_test.py <nonpareil-plus> <calculators folder>"""
import os, subprocess, sys, tempfile

exe, faces = sys.argv[1], sys.argv[2]
failures = 0

def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL:", what)

home = tempfile.mkdtemp()
env = dict(os.environ, QT_QPA_PLATFORM="offscreen", HOME=home, CFFIXED_USER_HOME=home,
           XDG_CONFIG_HOME=tempfile.mkdtemp(), XDG_DATA_HOME=tempfile.mkdtemp(), XDG_RUNTIME_DIR=tempfile.mkdtemp())

def run(*args):
    return subprocess.run([exe, "-f", faces, "--no-sound", *args], env=env, capture_output=True, text=True, timeout=120)

def shot(*args):
    png = os.path.join(tempfile.mkdtemp(), "w.png")
    r = run(*args, "--screenshot", png, "--screenshot-after", "700")
    return r, (open(png, "rb").read() if os.path.exists(png) else b"")

kml = os.path.join(faces, "41cx", "41cx.kml")
if not os.path.exists(kml):
    kml = os.path.join(faces, "41cx-adaptive", "41cx.kml")
shots = {}
for label, args in [("41cx", ["41cx"]), ("97", ["97"]), ("hp97", ["hp97"]), ("model option", ["--model", "41cx"]), ("upper case", ["41CX"]),
                    ("folder", ["15c-adaptive"]), ("kml path", [kml])]:
    r, png = shot(*args)
    check(r.returncode == 0 and "Cannot open" not in r.stderr, "%s: exit %d, %s" % (label, r.returncode, r.stderr.strip()[:200]))
    check(len(png) > 5000, "%s: no screenshot of a calculator was made" % label)
    shots[label] = png
check(shots["41cx"] == shots["model option"] == shots["upper case"], "41cx, --model 41cx and 41CX do not open the same calculator")
check(shots["97"] == shots["hp97"], "97 and hp97 do not open the same calculator")
check(shots["41cx"] != shots["97"], "41cx and 97 look the same")
check(shots["41cx"] != shots["folder"], "41cx and 15c-adaptive look the same")

r = run("nosuchmodel")
check(r.returncode != 0 and "no calculator is named" in r.stderr and "41cx" in r.stderr, "an unknown name: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))
r = run("--help")
check(r.returncode == 0 and "41cx" in r.stdout and "97" in r.stdout and "15c" in r.stdout, "--help does not list the calculators")
check("--console" in r.stdout and "--debug-pacs" in r.stdout, "--help does not list --console and --debug-pacs")
check("If the sound service starts later" in " ".join(r.stdout.split()), "--help omits how to recover sound")
r, png = shot("--console")   # alone: the HP-41CV, paused, with the debugger
check(r.returncode == 0 and "Cannot open" not in r.stderr and len(png) > 5000, "--console alone: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))
r, png = shot("--debug-pacs", "15c")
check(r.returncode == 0 and len(png) > 5000, "--debug-pacs: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))
print("%s: %d failure(s)" % ("FAILED" if failures else "ok", failures))
sys.exit(1 if failures else 0)
