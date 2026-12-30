#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Qt front end's command line: a calculator by name, by alias, by .kml path; an unknown name; --help names the calculators.
Usage: cli_test.py <nonpareil-plus> <calculators folder>"""
import locale, os, subprocess, sys, tempfile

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
adaptive = os.path.join(faces, "41cx-adaptive", "41cx.kml")
if os.path.exists(adaptive):
    r, png = shot(adaptive)
    check(r.returncode == 0 and len(png) > 5000, "41cx adaptive path: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))
    check(shots["41cx"] == png, "41cx does not open the default adaptive face")
    stock = os.path.join(faces, "41cx", "41cx.kml")
    if os.path.exists(stock):
        r, stock_png = shot(stock)
        check(r.returncode == 0 and len(stock_png) > 5000, "41cx stock path: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))
        check(shots["41cx"] != stock_png, "41cx opened the stock folder instead of the default face")

r = run("nosuchmodel")
check(r.returncode != 0 and "no calculator is named" in r.stderr and "41cx" in r.stderr, "an unknown name: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))
r = run("--help")
check(r.returncode == 0 and "41cx" in r.stdout and "97" in r.stdout and "15c" in r.stdout, "--help does not list the calculators")
check("--console" in r.stdout and "--debug-pacs" in r.stdout, "--help does not list --console and --debug-pacs")
check("If the sound service starts later" in " ".join(r.stdout.split()), "--help omits how to recover sound")
check("--keys" in r.stdout and "--show" in r.stdout and "--expect" in r.stdout, "--help does not list the headless flags")
check("--program" in r.stdout and "--mod" in r.stdout, "--help does not list --program and --mod")
# Qt takes over the user's locale, and the faces' numbers have a decimal point: a decimal comma must not lose calculators.
def decimal_comma():
    for name in ("de_DE.UTF-8", "fr_FR.UTF-8", "es_ES.UTF-8", "it_IT.UTF-8", "nl_NL.UTF-8", "pl_PL.UTF-8", "pt_BR.UTF-8", "sv_SE.UTF-8"):
        try:
            locale.setlocale(locale.LC_NUMERIC, name)
            if locale.localeconv()["decimal_point"] == ",":
                return name
        except locale.Error:
            pass
        finally:
            locale.setlocale(locale.LC_NUMERIC, "C")

comma = decimal_comma()
if comma:
    for args in (["--help"], ["--help", "--keys", "1"]):   # with a window's QApplication, and without
        listed = [subprocess.run([exe, "-f", faces, *args], env=dict(env, LC_ALL=name), capture_output=True, text=True, timeout=120).stdout
                  for name in ("C.UTF-8", comma)]
        check("41cx" in listed[0] and listed[0] == listed[1], "%s under %s does not list the same calculators" % (" ".join(args), comma))
    before = dict(env)
    for model in ("41cx", "12c"):   # the window: the face's numbers are read after Qt has started
        pictures = []
        for name in ("C.UTF-8", comma):
            env["LC_ALL"] = name
            r, png = shot(model)
            check(r.returncode == 0 and len(png) > 5000, "%s window under %s: exit %d, %s" % (model, name, r.returncode, r.stderr.strip()[:200]))
            pictures.append(png)
        check(pictures[0] == pictures[1], "%s looks different under %s" % (model, comma))
    env.clear()
    env.update(before)
else:
    print("SKIP: no locale with a decimal comma is installed")
r = run("15c", "--keys", "2 ENTER 3 +", "--expect", "5.0000")
check(r.returncode == 0 and "5.0000" in r.stdout, "headless 15c --expect: exit %d, %s %s" % (r.returncode, r.stdout.strip()[:80], r.stderr.strip()[:120]))
raw = os.path.join(tempfile.mkdtemp(), "nptest.raw")
open(raw, "wb").write(bytes([0xc0, 0, 0xf7, 0, 0x4e, 0x50, 0x54, 0x45, 0x53, 0x54, 0x12, 0x83, 0x13, 0x40, 0xc0, 0, 0x0d]))
r, png = shot("41cx", "--program", raw)
check(r.returncode == 0 and "Cannot" not in r.stderr and len(png) > 5000, "41cx --program window: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))
r, png = shot("41cv", "--mod", "TIME.MOD", "--program", raw)
check(r.returncode == 0 and "Cannot" not in r.stderr and len(png) > 5000, "41cv --mod --program window: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))
r, png = shot("41cv", "--mod", "TIME.MOD")
check(r.returncode == 0 and len(png) > 5000, "41cv --mod window: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))
r = run("41cx", "--program", raw, "--keys", 'XEQ "NPTEST"', "--expect", "5.0000")
check(r.returncode == 0 and "5.0000" in r.stdout, "headless 41cx --program: exit %d, %s %s" % (r.returncode, r.stdout.strip()[:80], r.stderr.strip()[:120]))
r, png = shot("--console")   # alone: the HP-41CV, paused, with the debugger
check(r.returncode == 0 and "Cannot open" not in r.stderr and len(png) > 5000, "--console alone: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))
r, png = shot("--debug-pacs", "15c")
check(r.returncode == 0 and len(png) > 5000, "--debug-pacs: exit %d, %s" % (r.returncode, r.stderr.strip()[:200]))


with tempfile.TemporaryDirectory() as temp:
    r, png = shot("41cv", "--mod", os.path.join(temp, "TIME.MOD"))
    check(r.returncode == 0 and len(png) > 5000 and "Cannot find module" in r.stderr,
          "missing module path: exit %d, %s" % (r.returncode, r.stderr[:150]))
    for option in ("--mod", "--program"):
        for kind, data in (("folder", None), ("missing", None), ("empty", b""), ("cut", b"\xc0\0\xf7\0N"), ("large", b"A" * 262145)):
            path = os.path.join(temp, kind + (".raw" if option == "--program" else ".mod"))
            if kind == "folder":
                os.mkdir(path)
            elif data is not None:
                with open(path, "wb") as f:
                    f.write(data)
            r = run("41cv", option, path, "--show")
            check(r.returncode == 2 and r.stderr, "headless %s %s: %d" % (option, kind, r.returncode))
            r, png = shot("41cv", option, path)
            check(r.returncode == 0 and len(png) > 5000 and "nonpareil-plus:" in r.stderr,
                  "window %s %s: %d %s" % (option, kind, r.returncode, r.stderr[:150]))
# The 41CV above already has TIME. Repeating a launch must keep one copy of it.
for module in ("TIME.MOD", "TIME.MOD:1", "TIME.MOD:2", "MATH.MOD:1"):
    r, png = shot("41cv", "--mod", module)
    refused = module in ("TIME.MOD:2", "MATH.MOD:1")
    check(r.returncode == 0 and len(png) > 5000 and ("nonpareil-plus:" in r.stderr) == refused,
          "repeat --mod %s: exit %d, %s" % (module, r.returncode, r.stderr[:200]))
r = run("41cv", "--mod", "TIME.MOD:1", "--mod", "TIME.MOD", "--show")
check(r.returncode == 0, "duplicate headless module: " + r.stderr)
r = run("41c", "--mod", "MEM.MOD:1", "--mod", "MEM.MOD:2", "--mod", "MEM.MOD:2", "--show")
check(r.returncode == 0, "two memory modules and a repeated second port: " + r.stderr)

# A launcher may pass just the program name, or a link outside the installation.
if sys.platform.startswith("linux"):
    import pathlib, shutil
    with tempfile.TemporaryDirectory() as temp:
        folder = pathlib.Path(temp)
        installed = folder / "usr" / "bin" / "nonpareil-plus"
        installed.parent.mkdir(parents=True)
        shutil.copy2(exe, installed)
        (installed.parent / "all-calculators").symlink_to(os.path.abspath(faces))
        (folder / "link").symlink_to(installed)
        for app in ("nonpareil-plus", "./link"):
            r = subprocess.run([app, "15c", "--keys", "2 ENTER 3 +", "--show"], cwd=temp, capture_output=True,
                               env=dict(env, PATH=str(installed.parent)), text=True, timeout=10)
            check(r.returncode == 0 and "5.0000" in r.stdout, "%s: %s" % (app, r.stderr))

for style in ("separate", "=", ":"):
    def option(name, value):
        if style == "separate":
            return ["--" + name, value]
        return [("/" if style == ":" else "--") + name + style + value]
    for model, extra, keys, want in [
            ("41cv", option("mod", "TIME.MOD") + option("program", raw), 'XEQ "NPTEST"', "5.0000"),
            ("25", option("switch", "0=1"), "2 ENTER 3 +", "5.00")]:
        args = option("faceplates", faces) + option("model", model) + extra
        args += option("keys", keys) + option("expect", want) + option("timeout", "5")
        r = subprocess.run([exe, *args], env=env, capture_output=True, text=True, timeout=15)
        check(r.returncode == 0 and want in r.stdout, "%s %s: %s" % (style, model, r.stderr))
for opt in ("--keys", "--keys=", "/keys:"):
    r = run("15c", "--show", opt)
    check(r.returncode == 2 and r.stderr, "accepted %s without a value" % opt)

if sys.platform != "win32":
    import pathlib
    with tempfile.TemporaryDirectory() as temp:
        face = pathlib.Path(kml).resolve()
        link = pathlib.Path(temp, "FACE.KML")
        link.symlink_to(face)
        for name in (str(face), os.path.relpath(link)):
            r = run(name, "/show")
            check(r.returncode == 0 and r.stdout.strip(), "cannot open %s: %s" % (name, r.stderr))

for model, option, value in [
        ("15c", "--timeout", "10abc"), ("15c", "--timeout", "99999999999"),
        ("25", "--switch", "256=1"), ("25", "--switch", "1=257"),
        ("15c", "--keys", "k4294967333"), ("15c", "--keys", "k99999999999"),
        ("41cv", "--mod", "TIME.MOD:4294967297"), ("41cv", "--mod", "TIME.MOD:99999999999")]:
    r = run(model, option, value, "--show")
    check(r.returncode == 2 and r.stderr, "accepted %s %s (exit %d)" % (option, value, r.returncode))
if os.path.exists("/dev/full"):
    with open("/dev/full", "wb") as full:
        r = subprocess.run([exe, "-f", faces, "15c", "--show"], env=env, stdout=full, stderr=subprocess.PIPE, timeout=10)
        check(r.returncode == 2 and r.stderr, "did not report the failed write")

for model in ("11c", "15c"):
    r = run(model, "--keys", "PI", "--expect", "3.1416")
    check(r.returncode == 0, "%s PI: %s %s" % (model, r.stdout, r.stderr))
    r = run(model, "--keys", "123 CLX", "--expect", "0.0000")
    check(r.returncode == 0, "%s CLX: %s %s" % (model, r.stdout, r.stderr))

r = run("--help", "--keys", "1")
check(r.returncode == 0 and all("--" + flag in r.stdout for flag in ("keys", "show", "switch", "expect", "mod", "program", "timeout")),
      "missing help with --keys: %s" % r.stderr)

with tempfile.TemporaryDirectory() as temp:
    for model in ("25", "67"):
        for loop in (False, True):
            file = os.path.join(temp, "run.txt")
            if model == "25":
                steps = ["1 01"] + ["f PAUSE 14 74"] * 6 + (["GTO 01 13 01"] if loop else ["2 02"])
                src = "model: 25\n" + "".join("%02d %s\n" % (i + 1, x) for i, x in enumerate(steps))
            else:
                src = "HP67\nPROGRAM\nLBL 1\n1\n" + "PAUSE\n" * 6 + ("GTO 1\n" if loop else "2\nR/S\n") + "END\n"
            with open(file, "w") as f:
                f.write(src)
            r = run(model, "--program", file, "--timeout", "3", "--keys", "R/S", "--expect", "2.00")
            ok = (r.returncode == 1 and "timeout" in r.stderr) if loop else r.returncode == 0
            check(ok, "%s loop %s: %d %s %s" % (model, loop, r.returncode, r.stdout, r.stderr))
    file = os.path.join(temp, "count.raw")
    with open(file, "wb") as f:
        f.write(bytes.fromhex("c000f400434e5411401df3434e54c0000d"))
    r = run("41cv", "--program", file, "--timeout", "3", "--keys", 'XEQ "CNT"', "--show")
    check(r.returncode == 1 and "timeout" in r.stderr, "41cv loop: %s %s" % (r.stdout, r.stderr))
print("%s: %d failure(s)" % ("FAILED" if failures else "ok", failures))
sys.exit(1 if failures else 0)
