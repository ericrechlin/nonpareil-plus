#!/usr/bin/env python3
"""36 Beams: the programs without a worked example are checked against beam theory, not against the programs.

Usage: python3 "05 36 Beams.formula.py" NAME    (NAME = 05b M, 05c WB, 05d DC, 05e TC, 05j WA, 05h GE, 05i GS, 05k SS, 05l NE)
prints the script of that program; the script files hold exactly these lines.

The reference is a direct integration of the beam (needs sympy), independent of the 41 code. The sign
convention is the book's: EI y'' = M(x), M' = V, V(0) = R_A is the reaction (y(x) is the book's EI*deflection,
negative for a downward load, which is how its example 1 comes out: EIy(50) = -240846.35, V(0) = 11.4919).
  - concentrated load W at a (CO), uniform load w from a to the end (WA), linear load 0 at a to w at the end (WB),
    couple M at a (M), jump EI*theta of slope at a (TC), jump EI*delta of deflection at a (DC);
  - left end S (y = M = 0), E (y = theta = 0), N (V = M = 0), G (V = theta = 0); right end E or S.
The load programs are run with the end code EE (both ends built in); the end codes SS, NE, GE, GS with a load of 100
at mid-span of a beam of length 100 (the EE-state registers of that load are poked: R02 = R04 = -1250, R03 = 50,
load table 50, -100, 3). The displays are those of the 41 (FIX 4, 10 digits, digit grouping).
"""
import sys
import sympy as sp

x, t = sp.symbols("x t")
L = sp.Integer(100)


def solve(loads, left, right):
    RA, MA, th0, y0 = sp.symbols("RA MA th0 y0")
    V = RA
    Mjump = thjump = yjump = 0
    one = lambda a: sp.Piecewise((0, x < a), (1, True))
    for kind, a, v in loads:
        a = sp.Integer(a)
        if kind == "CO":
            V -= v * one(a)
        elif kind == "WA":
            V -= v * sp.Piecewise((0, x < a), (x - a, True))
        elif kind == "WB":
            V -= v * sp.Piecewise((0, x < a), ((x - a) ** 2 / (2 * (L - a)), True))
        elif kind == "M":
            Mjump += v * one(a)
        elif kind == "TC":
            thjump += v * one(a)
        elif kind == "DC":
            yjump += v * one(a)
    M = MA + sp.integrate(V.subs(x, t), (t, 0, x)) + Mjump
    th = th0 + sp.integrate(M.subs(x, t), (t, 0, x)) + thjump
    y = y0 + sp.integrate(th.subs(x, t), (t, 0, x)) + yjump
    eqs = {"S": [y0, MA], "E": [y0, th0], "N": [RA, MA], "G": [RA, th0]}[left]
    eqs += {"E": [y.subs(x, L), th.subs(x, L)], "S": [y.subs(x, L), M.subs(x, L)]}[right]
    sol = sp.solve(eqs, [RA, MA, th0, y0], dict=True)[0]
    return {k: f.subs(sol) for k, f in dict(y=y, th=th, M=M, V=V).items()}


def show(v):
    """What the 41 displays in FIX 4 with digit grouping (10 digits at most)."""
    v = float(v)
    neg = v < 0
    a = abs(v)
    intd = len(str(int(a))) if a >= 1 else 1
    dec = max(0, min(4, 10 - intd))
    s = f"{a:,.{dec}f}"
    if dec == 4 and float(s.replace(",", "")) == 0:
        neg = False
    return ("-" if neg else "") + s


DCODE = {"y": "0", "th": "1 CHS", "M": "2 CHS", "V": "3 CHS"}
HEAD = "model: 41cx\nxeq: SIZE\nkeys: 014\n"


# The 41 works to 10 digits: two values of NE come out 0.003 (4e-10 relative) away from the exact ones; the script keeps
# what the calculator shows (the exact values are -7,291,666.667 and -4,166,666.667).
CALC = {("05l NE", "y", 25): "-7,291,666.670", ("05l NE", "y", 50): "-4,166,666.670"}


def probes(f, spec, name=""):
    out = "xeq: SF\nkeys: 00\n"
    for k, xv in spec:
        val = CALC.get((name, k, xv)) or show(f[k].subs(x, xv))
        out += f"keys: {DCODE[k]} STO 06\nkeys: {xv} STO 05\n" + "xeq: GG".ljust(31) + f"=> {val}\n"
    return out


LOADS = {  # name: (raw, name keys, prompt, a, value, kind)
    "05b M": ("05b M.txt", "M", "M", 40, 1000, "M"),
    "05c WB": ("05c WB.txt", "W B", "WB", 20, 2, "WB"),
    "05d DC": ("05d DC.txt", "D C", "EIY", 50, 100000, "DC"),
    "05e TC": ("05e TC.txt", "T C", "EIT", 30, 5000, "TC"),
    "05j WA": ("05j WA.txt", "W A", "WA", 20, 2, "WA"),
}
ENDS = {  # name: (raws, call, left, right)
    "05k SS": (["05g Q.txt", "05k SS.txt", "05n SE.txt", "05o FF.txt"], "SS", "S", "S"),
    "05l NE": (["05g Q.txt", "05l NE.txt", "05n SE.txt", "05o FF.txt"], "NE", "N", "E"),
    "05h GE": (["05g Q.txt", "05h GE.txt", "05o FF.txt"], "GE", "G", "E"),
    "05i GS": (["05g Q.txt", "05i GS.txt", "05h GE.txt", "05o FF.txt"], "GS", "G", "S"),
}

name = sys.argv[1]
if name in LOADS:
    raw, keys, prompt, a, val, kind = LOADS[name]
    f = solve([(kind, a, val)], "E", "E")
    s = HEAD + "raw: 05g Q.txt\nraw: 05f EE.txt\nraw: " + raw + "\nraw: 05o FF.txt\n"
    s += (f"# {kind} {val} at a = {a} on a beam of length 100 with both ends built in (EE): V(0) = R_A, M(0) = M_A, theta(0) = 0,\n"
          "# EIy at 30, V and M at 60, all from beam theory (05 36 Beams.formula.py)\n")
    s += "xeq: CLRG\nkeys: 8 STO 07\nkeys: 100 STO 05\n"
    s += "xeq: EE".ljust(31) + "=> a =\n"
    s += f"keys: {a} R/S".ljust(31) + "=> C-CH:\n"
    s += f"keys: {keys} R/S".ljust(31) + f"=> {prompt}\n"
    s += f"keys: {val} R/S".ljust(31) + "=> a =\n"
    s += "keys: 1 CHS R/S".ljust(31) + "=> -1.0000\n"
    s += probes(f, [("V", 0), ("M", 0), ("th", 0), ("y", 30), ("V", 60), ("M", 60)])
else:
    raws, call, left, right = ENDS[name]
    f = solve([("CO", 50, 100)], left, right)
    s = HEAD + "".join(f"raw: {r}\n" for r in raws)
    s += (f"# end code {call} ({left} at 0, {right} at the end), beam of length 100, load 100 at 50: the EE-state registers of that load are keyed\n"
          "# (R02 = R04 = -1250, R03 = 50, load table 50, -100, code 3, pointer 11), then the end code runs; values from beam theory\n"
          "# (05 36 Beams.formula.py): EIy at 0, 25 and 50, V, M and EI*theta at 0, M at 50\n")
    s += "xeq: CLRG\nkeys: 8 STO 07\nkeys: 100 STO 05\n"
    s += "keys: 1250 CHS STO 02\nkeys: 50 STO 03\nkeys: 1250 CHS STO 04\nkeys: 50 STO 08\nkeys: 100 CHS STO 09\nkeys: 3 STO 10\nkeys: 11 STO 07\n"
    s += f"xeq: {call}".ljust(31) + "=> a =\n"
    s += "keys: 1 CHS R/S".ljust(31) + "=> 0.0000\n"
    s += probes(f, [("y", 0), ("V", 0), ("M", 0), ("th", 0), ("y", 25), ("y", 50), ("M", 50)], name)
sys.stdout.write(s)
