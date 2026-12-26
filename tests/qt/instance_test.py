#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Settings > Single Instance and Single Instance per Calculator in the Qt front end.
Usage: instance_test.py <nonpareil-plus> <calculators folder>"""
import os, signal, subprocess, sys, tempfile, time

exe, faces = sys.argv[1], sys.argv[2]
failures = 0

def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL:", what)

def environment(options):
    """A fresh configuration with the given option bits on, Auto Save On Exit (16) off unless given, and a folder of its own for the instances' sockets."""
    base = tempfile.mkdtemp()
    if sys.platform == "darwin":
        # Qt's IniFormat follows XDG_CONFIG_HOME when it is set.
        conf = os.path.join(base, "config", "nonpareil-plus")
        os.makedirs(conf)
        with open(os.path.join(conf, "nonpareil-plus.ini"), "w") as f:
            f.write("[options]\n" + "".join("%d=%s\n" % (bit, str(bit in options).lower()) for bit in {16, *options}))
        data = os.path.join(base, "Library", "Application Support")
    else:
        conf = os.path.join(base, "config", "nonpareil-plus")
        os.makedirs(conf)
        with open(os.path.join(conf, "nonpareil-plus.conf"), "w") as f:
            f.write("[options]\n" + "".join("%d=%s\n" % (bit, str(bit in options).lower()) for bit in {16, *options}))
        data = os.path.join(base, "data")
    return dict(os.environ, QT_QPA_PLATFORM="offscreen", XDG_CONFIG_HOME=os.path.join(base, "config"),
                XDG_DATA_HOME=data, HOME=base, CFFIXED_USER_HOME=base, XDG_RUNTIME_DIR=base,
                NPQ_INSTANCE_DIR=os.path.join(base, "instances"))

def start(env, *args, shot=None, after=6000):
    cmd = [exe, "-f", faces, "--no-sound", *args]
    if shot:
        cmd += ["--screenshot", shot, "--screenshot-after", str(after)]
    return subprocess.Popen(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

def wait_listening(env, count=1):
    folder = env["NPQ_INSTANCE_DIR"]
    for _ in range(100):
        if os.path.isdir(folder) and len(os.listdir(folder)) >= count:
            time.sleep(0.3)
            return True
        time.sleep(0.1)
    return False

def finishes(process, seconds):
    try:
        process.wait(timeout=seconds)
        return True
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
        return False

def picture(path):
    return open(path, "rb").read() if os.path.exists(path) else b""

SINGLE, PER_MODEL = 4, 2048
tmp = tempfile.mkdtemp()

# What each calculator looks like on its own (no settings, one window).
env0 = environment([])
shots = {}
for name in ("15c", "41cx"):
    shots[name] = os.path.join(tmp, name + ".png")
    p = start(env0, name, shot=shots[name], after=800)
    check(finishes(p, 60), "%s alone did not finish" % name)
check(len(picture(shots["15c"])) > 5000 and picture(shots["15c"]) != picture(shots["41cx"]), "the reference pictures are no use")

# Single Instance: the second launch hands its calculator to the first window and quits at once.
env = environment([SINGLE])
first = start(env, "15c", shot=os.path.join(tmp, "single.png"), after=7000)
check(wait_listening(env), "the first window never listened")
second = start(env, "41cx", "--program", "ignored.raw", "--mod", "TIME.MOD")
check(finishes(second, 15) and second.returncode == 0, "second launch with startup files did not finish")
errors = second.stderr.read()
check(sum("--program" in line and "--mod" in line for line in errors.splitlines()) == 1,
      "Single Instance dropped startup files silently: " + errors)
second = start(env, "41cx")
check(finishes(second, 15) and second.returncode == 0, "Single Instance: the second launch did not hand over and quit (exit %s)" % second.returncode)
check(finishes(first, 60), "the first window did not finish")
check(picture(os.path.join(tmp, "single.png")) == picture(shots["41cx"]), "Single Instance: the first window does not show the HP-41CX that the second launch asked for")

# Single Instance with no calculator named: the running window is only brought forward, and keeps its own.
env = environment([SINGLE])
first = start(env, "15c", shot=os.path.join(tmp, "single2.png"), after=5000)
check(wait_listening(env), "the first window never listened (bare launch)")
second = start(env)
check(finishes(second, 15) and second.returncode == 0, "Single Instance: a launch with no calculator did not quit")
check(finishes(first, 60), "the first window did not finish (bare launch)")
check(picture(os.path.join(tmp, "single2.png")) == picture(shots["15c"]), "Single Instance: a bare launch changed the running window's calculator")

# Single Instance per Calculator: the same model is brought forward, another model gets a window of its own.
env = environment([PER_MODEL])
first = start(env, "41cx", shot=os.path.join(tmp, "model.png"), after=7000)
check(wait_listening(env), "the first window never listened (per calculator)")
same = start(env, "41cx")
check(finishes(same, 15) and same.returncode == 0, "per Calculator: a launch of the same model did not quit")
other_shot = os.path.join(tmp, "other.png")
other = start(env, "15c", shot=other_shot, after=800)
check(finishes(other, 60), "per Calculator: another model did not start a window of its own")
check(picture(other_shot) == picture(shots["15c"]), "per Calculator: the other model's own window shows something else")
check(finishes(first, 60), "the first window did not finish (per calculator)")
check(picture(os.path.join(tmp, "model.png")) == picture(shots["41cx"]), "per Calculator: the running window changed")

# Neither setting: every launch is a window of its own.
env = environment([])
first = start(env, "15c", shot=os.path.join(tmp, "free1.png"), after=5000)
check(wait_listening(env), "the first window never listened (no setting)")
second = start(env, "41cx", shot=os.path.join(tmp, "free2.png"), after=800)
check(finishes(second, 60) and picture(os.path.join(tmp, "free2.png")) == picture(shots["41cx"]), "no setting: the second launch did not get a window of its own")
check(finishes(first, 60) and picture(os.path.join(tmp, "free1.png")) == picture(shots["15c"]), "no setting: the first window was changed")

# A window that died without closing its socket does not hold the next launch up.
env = environment([SINGLE])
ghost = start(env, "15c", shot=os.path.join(tmp, "ghost.png"), after=60000)
check(wait_listening(env), "the window to be killed never listened")
ghost.send_signal(signal.SIGKILL)
ghost.wait()
late_shot = os.path.join(tmp, "late.png")
late = start(env, "41cx", shot=late_shot, after=800)
check(finishes(late, 60) and picture(late_shot) == picture(shots["41cx"]), "Single Instance: a leftover socket kept the next launch from starting")

# Single Instance with a document the running window cannot open: that window says so, and the launch still ends without a window of its own.
env = environment([SINGLE])
first = start(env, "15c")
check(wait_listening(env), "the first window never listened (bad document)")
second = start(env, os.path.join(tmp, "missing", "none.kml"))
check(finishes(second, 20), "Single Instance: a launch with a document that cannot be opened stayed, with a second window")
first.kill()
first.wait()

# Ended by the session (logout, shutdown, kill: SIGTERM), the window closes as from its own Exit: Auto Save On Exit keeps the state.
def kept_states(env):
    roots = [env["XDG_DATA_HOME"]]
    if sys.platform == "darwin":
        roots.append(os.path.join(env["HOME"], "Library", "Application Support"))
    found = []
    for root in roots:
        if not os.path.isdir(root):
            continue
        found.extend(os.path.join(folder, name) for folder, _, names in os.walk(root) for name in names
                     if name == "15c.nst" and os.path.basename(folder) == "state")
    return list(dict.fromkeys(found))

listing = os.path.join(tmp, "program.txt")   # a calculator that no one used is not saved
with open(listing, "w") as f:
    f.write("model: 15c\nLBL A\n1\nRTN\n")
for name, number in (("SIGTERM", signal.SIGTERM), ("SIGHUP", signal.SIGHUP), ("SIGINT", signal.SIGINT)):
    env = environment([16])   # Auto Save On Exit
    ended = start(env, "15c", "--program", listing)
    check(wait_listening(env), "the window to be ended never listened (%s)" % name)
    ended.send_signal(number)
    check(finishes(ended, 30), "%s did not end the program" % name)
    check(ended.returncode == 0, "%s: the program ended with %s, not as from Exit" % (name, ended.returncode))
    check(len(kept_states(env)) == 1 and os.path.getsize(kept_states(env)[0]) > 1000, "%s: Auto Save On Exit kept no state" % name)

print("%s: %d failure(s)" % ("FAILED" if failures else "ok", failures))
sys.exit(1 if failures else 0)
