# SPDX-License-Identifier: GPL-2.0-or-later
"""Input for a single private Xvfb, isolated from the runner if Xlib exits on a broken connection."""
import ctypes as c
import os
import sys

# Only connect to the display just allocated by Xvfb, read directly from its -displayfd pipe.
with os.fdopen(int(sys.argv[1])) as pipe:
    number = pipe.readline().strip()
if not number.isdecimal():
    sys.exit("No display from Xvfb")
display = ":" + number
x = c.CDLL("libX11.so.6")
test = c.CDLL("libXtst.so.6")
x.XOpenDisplay.restype = c.c_void_p
x.XStringToKeysym.restype = c.c_ulong
x.XKeysymToKeycode.restype = c.c_ubyte
connection = c.c_void_p(x.XOpenDisplay(display.encode()))
if not connection:
    sys.exit("Cannot open the private display")
print(display, flush=True)
for line in sys.stdin:
    command, *args = line.split()
    if command == "move":
        ok = test.XTestFakeMotionEvent(connection, 0, int(args[0]), int(args[1]), 0)
    elif command in ("press", "release"):
        ok = test.XTestFakeButtonEvent(connection, int(args[0]), command == "press", 0)
    elif command in ("down", "up"):
        key = {"alt": "Alt_L", "super": "Super_L"}.get(args[0], args[0])
        code = x.XKeysymToKeycode(connection, c.c_ulong(x.XStringToKeysym(key.encode())))
        ok = code and test.XTestFakeKeyEvent(connection, code, command == "down", 0)
    else:
        sys.exit("Unknown input command")
    if not ok:
        sys.exit("Cannot send " + line)
    x.XSync(connection, 0)
    print("ok", flush=True)
