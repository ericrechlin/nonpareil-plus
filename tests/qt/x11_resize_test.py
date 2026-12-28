#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Resizing the window of the Qt front end with a real mouse, under a real X server and window manager.
Usage: x11_resize_test.py <nonpareil-plus> <calculators folder> [-r ROUNDS] [-w WINDOW-MANAGER -g "KEY BUTTON"]
Needs Xvfb, dbus-daemon, a window manager (openbox unless named), a C compiler, libXtst, wmctrl, xwininfo and xprop; without them it is skipped (77)."""
import argparse, concurrent.futures, ctypes, os, re, select, shutil, signal, subprocess, sys, tempfile, threading, time

parser = argparse.ArgumentParser()
parser.add_argument("exe"); parser.add_argument("faces")
parser.add_argument("-r", "--rounds", type=int, default=1)
parser.add_argument("-w", "--wm", default="openbox")
parser.add_argument("-g", "--grab", default="alt 3", help="the key and the mouse button that resize a window in this window manager")
parser.add_argument("-k", "--keep", help="a folder for the logs")
args = parser.parse_args()
missing = [tool for tool in ("Xvfb", "dbus-daemon", args.wm.split()[0], "wmctrl", "xwininfo", "xprop", "cc") if not shutil.which(tool)]
try:
    ctypes.CDLL("libXtst.so.6")
except OSError:
    missing.append("libXtst")
if sys.platform != "linux" or missing:
    print("skipped: this computer has no", ", ".join(missing) or "X11")
    sys.exit(77)
SCREEN = (1600, 1200)
KEY, BUTTON = args.grab.split()
BORDER_BUTTON = 1
QUIET = subprocess.DEVNULL
abort = threading.Event()
SLOW = os.path.join(os.path.dirname(os.path.abspath(__file__)), "x11_slow_manager.c")
INPUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "x11_input.py")
# name: where in the window the drag starts (parts of its size), and how far it goes
DRAGS = {"corner a little": (.9, .9, 7, 5), "corner": (.9, .9, 120, 70), "right edge": (.95, .5, 90, 0),
         "to a tall shape": (.9, .9, -500, 420), "to a wide shape": (.9, .9, 760, 0)}


def stop_group(process):
    """Stop even the children of a wrapper that has itself gone away. Return the last signal sent."""
    sent = None
    for sig in (signal.SIGTERM, signal.SIGKILL):
        try:
            os.killpg(process.pid, sig)
            sent = sig
            for _ in range(40):
                process.poll()   # reap the leader
                os.killpg(process.pid, 0)
                time.sleep(.05)
        except ProcessLookupError:
            process.wait(timeout=2)
            return sent
    raise RuntimeError(f"process group {process.pid} still alive after stopping {process.args[0]}")


class Desktop:
    """An X server with a window manager and the program in it."""
    def __init__(self, model, keep=True, screen=SCREEN, slow=None):
        self.home = tempfile.mkdtemp(prefix="npq-x11-")
        conf = os.path.join(self.home, "config", "nonpareil-plus")
        os.makedirs(conf); os.makedirs(os.path.join(self.home, "run"), mode=0o700)
        with open(os.path.join(conf, "nonpareil-plus.conf"), "w") as f:
            f.write("[General]\nproportions=%s\n[options]\n16=false\n" % str(keep).lower())
        bus = os.path.join(self.home, "run", "bus")
        self.env = dict(os.environ, DISPLAY="", HOME=self.home, XDG_RUNTIME_DIR=os.path.join(self.home, "run"),
                        XDG_CONFIG_HOME=os.path.join(self.home, "config"), XDG_DATA_HOME=os.path.join(self.home, "data"),
                        DBUS_SESSION_BUS_ADDRESS="unix:path=" + bus, QT_QPA_PLATFORM="xcb", NPQ_DEBUG_RESIZE="1",
                        KWIN_COMPOSE="N", KDE_DEBUG="1")  # no compositing or KDE crash handler on the virtual screen
        self.command = [args.exe, "-f", args.faces, "--no-sound", os.path.join(args.faces, model + "-adaptive", model + ".kml")]
        self.log = os.path.join(self.home, "log")
        self.running, self.services = [], []
        self.manager = None
        try:
            # Let Xvfb pick an unused display. Never send input to a desktop already running.
            server = self.launch(["Xvfb", "-displayfd", "1", "-nolisten", "tcp", "-noreset", "-screen", "0", "%dx%dx24" % screen],
                                 stdout=subprocess.PIPE)
            self.services.append(server)
            with server.stdout:
                fd = server.stdout.fileno()
                self.driver = self.launch([sys.executable, "-I", INPUT, str(fd)], pass_fds=(fd,),
                                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
            self.services.append(self.driver)
            display = self.reply()
            if not re.fullmatch(r":\d+", display): raise RuntimeError("no private display")
            self.env["DISPLAY"] = display
            self.services.append(self.launch(["dbus-daemon", "--session", "--nofork", "--nopidfile",
                                              "--address=" + self.env["DBUS_SESSION_BUS_ADDRESS"]]))
            self.until(lambda: os.path.exists(bus), "the session bus")
            self.manager = self.launch((["env", "LD_PRELOAD=" + slow] if slow else []) + args.wm.split())
            self.services.append(self.manager)
            self.until(lambda: "Name: " in self.sh("wmctrl -m"), "the window manager")
            self.start()
        except BaseException:
            abort.set()
            self.stop()
            raise

    def launch(self, command, stdout=QUIET, **options):
        with open(self.log, "a") as log:
            process = subprocess.Popen(command, env=self.env, cwd=self.home, stdout=stdout, stderr=log, start_new_session=True, **options)
        self.running.append(process)
        return process

    def reply(self):
        if not select.select([self.driver.stdout], [], [], 10)[0]: raise RuntimeError("no reply from the input driver")
        line = self.driver.stdout.readline()
        self.check_services()
        return line.strip()

    def send(self, *events):
        for event in events:
            self.check_services()
            print(event, file=self.driver.stdin, flush=True)
            if self.reply() != "ok": raise RuntimeError("the input driver failed")

    def turn(self):
        self.send("down alt", "down v", "up v", "up alt")
        time.sleep(.5)
        self.send("down r", "up r")

    def check_services(self):
        for service in self.services:
            if service.poll() is not None:
                abort.set()
                raise RuntimeError(f"{service.args[0]} exited during the test ({service.returncode})")

    def start(self, place=True):
        self.program = self.launch(self.command)
        self.until(lambda: self.sh("wmctrl -l").strip(), "the window")
        time.sleep(2)
        self.id = self.sh("wmctrl -l").split()[0]
        self.sh(("wmctrl -ir %s -e 0,20,20,-1,-1; " % self.id if place else "") + "wmctrl -ia " + self.id)
        time.sleep(1)

    def until(self, ready, what):
        for _ in range(60):
            self.check_services()
            if ready(): return
            time.sleep(.25)
        raise RuntimeError("no sign of " + what)

    def sh(self, command):
        self.check_services()
        return subprocess.run(command, shell=True, env=self.env, stdout=subprocess.PIPE, stderr=QUIET, text=True, timeout=60).stdout

    def place(self):   # x, y, width, height of the window without its frame
        text = self.sh("xwininfo -id " + self.id)
        return [int(re.search(key + r":\s+(-?\d+)", text).group(1)) for key in ("Absolute upper-left X", "Absolute upper-left Y", "Width", "Height")]

    def drawn(self):   # the sizes of the calculator's part of the window and of the face in it, as the program printed them
        found = re.findall(r"widget (\d+)x(\d+).*the core drew (\d+)x(\d+)", open(self.log).read())
        return [tuple(map(int, f)) for f in found]

    def drag(self, x, y, dx, dy, key=None, hold=.5, steps=40, together=False):
        left, top, width, height = self.place()
        x, y = int(left + width * x), int(top + height * y)
        self.send(f"move {x} {y}", f"down {KEY}", f"press {BUTTON}")   # the nearest corner or edge
        time.sleep(.2)
        self.seen = []   # the window's sizes on the way
        for i in range(1, steps + 1):
            if key and i == steps // 2: self.send("down " + key)
            self.send(f"move {x + dx * i // steps} {y + dy * i // steps}")
            time.sleep(.03)
            self.seen.append(tuple(self.place()[2:]))
        time.sleep(hold)
        held = self.place()
        self.send(f"release {BUTTON}", *(["up " + key] if key and together else []), f"up {KEY}")
        time.sleep(2)
        if key and not together: self.send("up " + key); time.sleep(1)   # let go, it changes nothing any more
        return held

    def pull(self, edge, far, steps):
        """The window's border itself, pulled outward by `far` pixels (inward: less than 0). The window's sizes on the way."""
        extents = self.sh("xprop -id %s _NET_FRAME_EXTENTS" % self.id).split("=")[-1]
        west, east, north, south = [max(1, int(v)) for v in re.findall(r"\d+", extents)] or [1] * 4
        left, top, width, height = self.place()
        x, y = left + width // 2, top + height // 2
        dx = far * (("right" in edge) - ("left" in edge)); dy = far * (("bottom" in edge) - ("top" in edge))
        if "left" in edge: x = left - west
        if "right" in edge: x = left + width + east - 1
        if "top" in edge: y = top - north
        if "bottom" in edge: y = top + height + south - 1
        self.send(f"move {x} {y}"); time.sleep(.2)
        self.send(f"press {BORDER_BUTTON}"); time.sleep(.1)
        sizes = [(width, height)]
        if steps > 10: way = [i / steps for i in range(1, steps + 1)]
        else: way = [.94 * i / steps for i in range(1, steps + 1)] + [.96, .98, 1]   # a hand slows down; KWin skips moves while the program draws
        for part in way:
            self.send(f"move {round(x + dx * part)} {round(y + dy * part)}")
            if steps > 10 or part > .95: sizes.append(tuple(self.place()[2:]))
            time.sleep(.06 if part > .95 else .01)
        for _ in range(8): time.sleep(.06); sizes.append(tuple(self.place()[2:]))
        self.send(f"release {BORDER_BUTTON}")
        time.sleep(2)
        return sizes

    def stop(self):
        errors = []
        # The manager needs its display and bus until it exits. Never leave the next row a running session.
        for process in reversed(self.running):
            if process in self.services and process.poll() is not None:
                errors.append(f"{process.args[0]} exited during the test ({process.returncode})")
            try:
                sent = stop_group(process)
                # KWin handles TERM itself and returns the signal number as its exit status.
                handled = process is self.manager and sent == signal.SIGTERM and process.returncode == signal.SIGTERM
                if process in self.services and process.returncode not in (0, -signal.SIGTERM) and not handled:
                    errors.append(f"{process.args[0]} failed on shutdown ({process.returncode})")
            except (OSError, RuntimeError, subprocess.TimeoutExpired) as e:
                errors.append(str(e))
            finally:
                if process.stdin:
                    try: process.stdin.close()
                    except BrokenPipeError: pass
                if process.stdout: process.stdout.close()
        if errors: abort.set()
        try:
            if args.keep and os.path.isfile(self.log):
                os.makedirs(args.keep, exist_ok=True)
                shutil.copy(self.log, os.path.join(args.keep, os.path.basename(self.home) + ".log"))
        finally:
            shutil.rmtree(self.home, ignore_errors=True)
        if errors: raise RuntimeError(", ".join(errors))


def shape(width, height):
    return "landscape" if width > height else "portrait"


def drag_keeps_proportions(model, name):
    """The window ends with the size of the face, in the orientation it had, whole on the screen."""
    d = Desktop(model)
    try:
        _, _, width, height = d.place()
        _, _, face_w, face_h = d.drawn()[-1]
        bar = height - face_h
        d.drag(*DRAGS[name])
        _, _, w, h = d.place()
        widget_w, widget_h, core_w, core_h = d.drawn()[-1]
        wrong = []
        if (w, h - bar) != (widget_w, widget_h): wrong.append("the window has %dx%d for the calculator, the program thinks %dx%d" % (w, h - bar, widget_w, widget_h))
        if (core_w, core_h) != (widget_w, widget_h): wrong.append("the face is %dx%d in %dx%d" % (core_w, core_h, widget_w, widget_h))
        if shape(core_w, core_h) != shape(face_w, face_h): wrong.append("the face turned")
        if abs(core_w * face_h / face_w - core_h) > 2 and abs(core_h * face_w / face_h - core_w) > 2: wrong.append("the face is %dx%d, not in the proportions of %dx%d" % (core_w, core_h, face_w, face_h))
        if w > SCREEN[0] or h > SCREEN[1]: wrong.append("the window is %dx%d on a screen of %dx%d" % (w, h, *SCREEN))
        if (w, h) == (width, height): wrong.append("the window did not change")
        time.sleep(.4)
        if d.place()[2:] != [w, h]: wrong.append("the window kept changing size after the drag")
        return "%dx%d to %dx%d" % (width, height, w, h), wrong
    finally:
        d.stop()


def edges(model, steps):
    """The border pulled with the mouse: the window goes where the mouse goes, never back, and keeps the size, in the proportions."""
    d = Desktop(model)
    try:
        wrong = []
        d.sh("wmctrl -ir %s -e 0,400,250,-1,-1" % d.id); time.sleep(1)
        bar = d.place()[3] - d.drawn()[-1][3]
        for edge in ("right", "bottom", "left", "top", "bottom right", "top left"):
            for far in (-100, 100):
                before = d.place(); face_w, face_h = d.drawn()[-1][2:]
                sizes = d.pull(edge, far, steps); after = d.place()
                what = "%s edge pulled by %+d: %dx%d, held %dx%d, then %dx%d" % (edge, far, *before[2:], *sizes[-1], *after[2:])
                sides = [i for i, names in enumerate((("left", "right"), ("top", "bottom"))) if any(n in edge for n in names)]
                for i in sides:
                    if abs(sizes[-1][i] - sizes[0][i] - far) > 3: wrong.append(what + ": the window does not follow the mouse")
                    if any((b[i] - a[i]) * far < 0 for a, b in zip(sizes, sizes[1:])): wrong.append(what + ": it went against the mouse")
                if min(abs(after[2 + i] - before[2 + i] - far) for i in sides) > 4: wrong.append(what + ": the size was not kept")
                if off_shape(after[2], after[3] - bar, face_w, face_h) > 2: wrong.append(what + ": out of proportion")
                if (after[2], after[3] - bar) * 2 != d.drawn()[-1]: wrong.append(what + ": the face does not fill the window")
                for i, name in ((0, "left"), (1, "top")):   # the edge across stands still
                    stays = before[i] + before[2 + i] - after[i] - after[2 + i] if name in edge else before[i] - after[i]
                    if abs(stays) > 1: wrong.append(what + ": the opposite edge moved by %d" % stays)
        return "%d pulls" % 12, wrong
    finally:
        d.stop()


def held_up(model):
    """Openbox held up inside a drag's last step and before the release: the corner across stands still, also over several drags."""
    with tempfile.TemporaryDirectory(prefix="npq-slow-") as folder:
        slow = os.path.join(folder, "slow.so")
        subprocess.run(["cc", "-shared", "-fPIC", "-o", slow, SLOW, "-ldl"], check=True)
        d = Desktop(model, slow=slow)
        try:
            wrong = []
            d.sh("wmctrl -ir %s -e 0,300,300,-1,-1" % d.id); time.sleep(1)
            for corner, far in (("top left", 100), ("bottom right", 20), ("top left", -100), ("top left", 100), ("bottom right", -100)):
                left, top, width, height = before = d.place()
                frame = [int(v) for v in re.findall(r"\d+", d.sh("xprop -id %s _NET_FRAME_EXTENTS" % d.id).split("=")[-1])]
                out = -1 if corner == "top left" else 1
                x, y = (left - frame[0], top - frame[2]) if out < 0 else (left + width + frame[1] - 1, top + height + frame[3] - 1)
                d.send(f"move {x} {y}"); time.sleep(.2)
                d.send(f"press {BORDER_BUTTON}"); time.sleep(.1)
                for part in (.3, .7): d.send(f"move {round(x + out * far * part)} {round(y + out * far * part)}"); time.sleep(.1)
                for name in ("slow-move", "slow-up"): open(os.path.join(d.home, name), "w").close()
                d.send(f"move {x + out * far} {y + out * far}"); time.sleep(.5)
                held = d.place()
                d.send(f"release {BORDER_BUTTON}"); time.sleep(2)
                after = d.place()
                what = "%s corner pulled by %+d: %s, held %s, then %s" % (corner, far, before, held, after)
                if [name for name in ("slow-move", "slow-up") if os.path.exists(os.path.join(d.home, name))]: wrong.append(what + ": Openbox was not held up")
                if max(abs(held[2 + i] - before[2 + i] - far) for i in (0, 1)) > 3: wrong.append(what + ": the window does not follow the mouse")
                if (after[2], after[3]) == (held[2], held[3]): wrong.append(what + ": it was not corrected")
                still = [(p[0] + p[2], p[1] + p[3]) if out < 0 else (p[0], p[1]) for p in (before, after)]
                if max(abs(a - b) for a, b in zip(*still)) > 1: wrong.append(what + ": the corner across moved from %d,%d to %d,%d" % (*still[0], *still[1]))
            return "5 pulls", wrong
        finally:
            d.stop()


def off_shape(w, h, face_w, face_h):   # how many pixels the size is away from the proportions, at the nearer side
    return min(abs(w * face_h / face_w - h), abs(h * face_w / face_h - w))


def border(model, case):
    """While it is dragged the window has the size of the mouse; let go, it takes the proportions, and only where it is to."""
    d = Desktop(model, keep=case != "Keep Proportions off")
    try:
        bar = d.place()[3] - d.drawn()[-1][3]
        wrong, before = [], shape(*d.drawn()[-1][2:])
        if case == "turned":
            d.turn(); time.sleep(1.5)
            face, window = d.drawn()[-1], d.place()
            if shape(*face[2:]) == before: wrong.append("Rotate Orientation did not turn it")
            if (window[2], window[3] - bar) != face[:2]: wrong.append("turned, the window has %dx%d for a face of %dx%d" % (window[2], window[3] - bar, *face[2:]))
        if case == "without the menu bar":
            d.program.terminate(); d.program.wait(timeout=20)
            with open(os.path.join(d.home, "config", "nonpareil-plus", "nonpareil-plus.conf")) as f: text = f.read()
            with open(os.path.join(d.home, "config", "nonpareil-plus", "nonpareil-plus.conf"), "w") as f: f.write(text.replace("[options]\n", "[options]\n%d=false\n" % MENU))
            time.sleep(1); d.start(); bar = d.place()[3] - d.drawn()[-1][3]
        width, height = d.place()[2:]
        face_w, face_h = d.drawn()[-1][2:]
        if case == "without the menu bar" and bar: wrong.append("there is still a bar of %d" % bar)
        if case == "as it is":
            with open(d.log) as f: opened = tuple(map(int, re.search(r"resize -1x-1 -> (\d+)x(\d+)", f.read()).groups()))
            if (width, height) != opened: wrong.append("opened with %dx%d, the window became %dx%d" % (*opened, width, height))
        end = d.drag(.9, .9, 150, 60, key="Control_L" if case.startswith("Ctrl") else None, together=case == "Ctrl, let go with the mouse")
        d.seen.append(tuple(end[2:]))   # the last step may have come after the look at it
        free = {"Keep Proportions off": d.seen, "Ctrl in the middle": d.seen[-8:], "Ctrl, let go with the mouse": d.seen[-8:]}.get(case, [])
        for side, far in ((0, 150), (1, 60)):
            way = [size[side] for size in d.seen]
            if any(b < a for a, b in zip(way, way[1:])) or abs(way[-1] - (width, height)[side] - far) > 8:
                wrong.append("the window does not follow the mouse: %s" % " ".join("%dx%d" % size for size in d.seen[::4]))
                break
        if not free:
            w, h = d.place()[2:]
            if (w, h - bar) * 2 != d.drawn()[-1]: wrong.append("the face does not fill the window after release")
            if off_shape(w, h - bar, face_w, face_h) > 2: wrong.append("released, the window is %dx%d, out of proportion" % (w, h))
        if len(set(d.seen)) < 5: wrong.append("the window took only %d sizes" % len(set(d.seen)))
        if free and off_shape(free[-1][0], free[-1][1] - bar, face_w, face_h) <= 2: wrong.append("the proportions were held")
        if free and abs(d.place()[2] - free[-1][0]) + abs(d.place()[3] - free[-1][1]) > 0: wrong.append("dragged freely to %dx%d, it ended with %dx%d" % (*free[-1], *d.place()[2:]))
        return "%dx%d to %dx%d" % (width, height, *d.place()[2:]), wrong
    finally:
        d.stop()


def large(model, case):
    """Maximized or full screen: the face that fills the window better, in its proportions; then all is as before."""
    d = Desktop(model, screen={"15c": (900, 1500), "41cx": (1600, 1000)}[model])   # the other shape than the face starts in
    states = "fullscreen" if case == "full screen" else "maximized_vert,maximized_horz"
    try:
        wrong = []
        if case == "closed after resizing":
            start = d.place()[2:]
            if model == "15c": d.drag(.9, .9, -120, -70)   # already as wide as the screen
            else: d.drag(*DRAGS["corner"])
            if d.place()[2:] == start: wrong.append("the first drag did not resize the window")
        place, face = d.place(), d.drawn()[-1]
        d.sh("wmctrl -ir %s -b add,%s" % (d.id, states)); time.sleep(1.5)
        if case in ("closed and started again", "closed after resizing"):
            d.sh("wmctrl -ic " + d.id); d.program.wait(20)
            d.start(place=False)
            state = d.sh("xprop -id %s _NET_WM_STATE" % d.id)
            if not all("_NET_WM_STATE_MAXIMIZED_" + side in state for side in ("VERT", "HORZ")):
                wrong.append("it did not start maximized")
        room_w, room_h, w, h = d.drawn()[-1]
        if room_w < d.place()[2] - 2: wrong.append("the window is %dx%d, its face's place %dx%d" % (*d.place()[2:], room_w, room_h))
        if shape(w, h) == shape(*face[2:]): wrong.append("the face did not turn")
        if min(room_w - w, room_h - h) > 3: wrong.append("the face is %dx%d in %dx%d" % (w, h, room_w, room_h))
        if case == "turned there":
            d.turn(); time.sleep(1)
            if shape(*d.drawn()[-1][2:]) != shape(*face[2:]): wrong.append("Rotate Orientation did not turn it")
        d.sh("wmctrl -ir %s -b remove,%s" % (d.id, states)); time.sleep(2)
        after = d.place(), d.drawn()[-1]
        if after[0][2:] != place[2:] or after[1] != face: wrong.append("restored, the window is %dx%d with a face of %dx%d, not %dx%d with %dx%d" % (*after[0][2:], *after[1][2:], *place[2:], *face[2:]))
        d.drag(*DRAGS["corner"])
        if shape(*d.drawn()[-1][2:]) != shape(*face[2:]): wrong.append("a drag after that turned the face")
        return "%dx%d, large %dx%d, back %dx%d" % (*face[2:], w, h, *after[1][2:]), wrong
    finally:
        d.stop()


def tile():
    """A desktop can assign half the work area without reporting a mouse drag."""
    d = Desktop("41cx", screen=(1920, 1200))
    try:
        d.sh("wmctrl -ir %s -e 0,0,0,950,1150" % d.id)
        time.sleep(2)
        _, _, w, h = d.place()
        outer = list(map(int, re.findall(r"\d+", d.sh("xprop -id %s _NET_FRAME_EXTENTS" % d.id).split("=")[-1])))
        wrong = []
        if h + sum(outer[2:]) > 1200 or h < 1100: wrong.append("tiled height does not fit the screen")
        if d.drawn()[-1][:2] != d.drawn()[-1][2:]: wrong.append("face does not fill the window")
        return "950x1150 to %dx%d" % (w, h), wrong
    finally:
        d.stop()


def quick(model):
    """Maximized before a zoom has settled, the window goes back to the zoomed size."""
    d = Desktop(model)
    def zoom(key): d.send("down Control_L", "down " + key, "up " + key, "up Control_L")
    try:
        start = d.place()[2:]
        zoom("minus"); time.sleep(2)
        small = d.place()[2:]
        zoom("equal"); time.sleep(2)
        back, wrong = d.place()[2:], []
        if small == start: wrong.append("Zoom Out did nothing")
        zoom("minus")
        d.sh("wmctrl -ir %s -b add,maximized_vert,maximized_horz" % d.id); time.sleep(2)
        if d.place()[2:] in (start, small): wrong.append("it was not maximized")
        d.sh("wmctrl -ir %s -b remove,maximized_vert,maximized_horz" % d.id); time.sleep(2)
        if d.place()[2:] != small: wrong.append("restored with %dx%d, not %dx%d" % (*d.place()[2:], *small))
        return "%dx%d, zoomed to %dx%d, back %dx%d" % (*start, *small, *back), wrong
    finally:
        d.stop()


MENU = 64   # NPQ_OPT_MENU in qt_bridge.h
TESTS = [("border: %s, %s" % (model, case), border, (model, case)) for model in ("15c", "41cx")
         for case in ("as it is", "turned", "without the menu bar", "Ctrl in the middle", "Ctrl, let go with the mouse", "Keep Proportions off")]
TESTS += [("the border of %s in %d steps" % (model, steps), edges, (model, steps)) for model in ("15c", "41cx") for steps in (4, 40)]
if args.wm == "openbox": TESTS += [("the border of %s, the window manager held up" % model, held_up, (model,)) for model in ("15c", "41cx")]
TESTS.append(("tiled HP-41CX", tile, ()))
TESTS += [("maximized right after a zoom, %s" % model, quick, (model,)) for model in ("15c", "41cx")]
TESTS += [("large: %s, %s" % (model, case), large, (model, case)) for model in ("15c", "41cx")
          for case in ("maximized", "full screen", "turned there", "closed and started again", "closed after resizing")]
TESTS += [("%s, %s" % (model, name), drag_keeps_proportions, (model, name)) for model in ("15c", "41cx") for name in DRAGS
         if name != ("to a wide shape" if model == "15c" else "to a tall shape")]


def run(test):
    if abort.is_set(): return None
    name, work, given = test
    try:
        said, wrong = work(*given)
    except Exception as e:
        said, wrong = "", ["%s: %s" % (type(e).__name__, e)]
    print("%s  %s: %s%s" % ("FAIL" if wrong else "ok  ", name, said, " | " + "; ".join(wrong) if wrong else ""), flush=True)
    return bool(wrong)


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    results = list(pool.map(run, TESTS * args.rounds))
failed, skipped = results.count(True), results.count(None)
print("%s: %d of %d wrong" % (args.wm, failed, len(results) - skipped))
if skipped: print(f"NOT COMPLETE: {skipped} not run after a desktop failed")
sys.exit(1 if failed or skipped else 0)
