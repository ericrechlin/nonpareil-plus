#!/usr/bin/env python3
"""09b Nusselt and Biot Numbers: no worked example in the book, so the script lines are computed from
the documented equations (Table of Equations, book page 58):  Nu = Bi = h x / k,  Nu_ab = kc x / Dab.
Independent of the program.  Prints the script lines (ENG 3 display: four significant digits)."""
from math import floor, log10


def eng3(v):
    e = floor(log10(abs(v)))
    e3 = e - e % 3
    m = v / 10 ** e3
    digits = 3 if abs(m) < 10 else 2 if abs(m) < 100 else 1
    return f"{round(m, digits):.{digits}f}E{e3}"


h, x, k = 50.0, 0.5, 0.34          # Nu from h, x, k
print("xeq: NU                        => H")
print("keys: 50 R/S                   => X")
print("keys: .5 R/S                   => K")
print("keys: .34 R/S                  => NU")
print(f"keys: R/S                      => NU={eng3(h * x / k)}")
Bi = 10.0                          # k from h, x, Bi
print("xeq: BI                        => H")
print("keys: 50 R/S                   => X")
print("keys: .5 R/S                   => K")
print("keys: R/S                      => BI")
print(f"keys: 10 R/S                   => K={eng3(h * x / Bi)}")
kc, x, Dab = 0.03, 0.5, 0.01       # Nu_ab from kc, x, Dab (label "NUab" is lower case: keyed by line number)
print("keys: shift RCL . 0 0 9        # GTO .009, the line of LBL \"NUab\"")
print("keys: R/S                      => Kc")
print("keys: .03 R/S                  => X")
print("keys: .5 R/S                   => Dab")
print("keys: .01 R/S                  => NUab")
print(f"keys: R/S                      => NUab={eng3(kc * x / Dab)}")
