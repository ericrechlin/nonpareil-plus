#!/usr/bin/env python3
"""09c Stanton and Lewis Numbers: no worked example, so the script lines are computed from the
documented equations (book page 58):  St = h / (rho v cp),  Le = kc / (rho cp Dab).
Independent of the program.  Prints the script lines (ENG 3 display: four significant digits)."""
from math import floor, log10


def eng3(v):
    e = floor(log10(abs(v)))
    e3 = e - e % 3
    m = v / 10 ** e3
    digits = 3 if abs(m) < 10 else 2 if abs(m) < 100 else 1
    return f"{round(m, digits):.{digits}f}E{e3}"


h, rho, v, cp = 50.0, 62.3, 37.0, 1.0           # St from h, rho, v, cp
print("xeq: ST                        => H")
print("keys: 50 R/S                   => D")
print("keys: 62.3 R/S                 => V")
print("keys: 37 R/S                   => CP")
print("keys: 1 R/S                    => ST")
print(f"keys: R/S                      => ST={eng3(h / (rho * v * cp))}")
kc, rho, cp, Le = 0.3, 62.3, 1.0, 2.0           # Dab from kc, rho, cp, Le (label "Le" is lower case: keyed by line number)
print("keys: shift RCL . 0 0 1        # GTO .001, the line of LBL \"Le\"")
print("keys: R/S                      => Kc")
print("keys: .3 R/S                   => D")
print("keys: 62.3 R/S                 => Dab")
print("keys: R/S                      => CP")
print("keys: 1 R/S                    => Le")
print(f"keys: 2 R/S                    => Dab={eng3(kc / (rho * cp * Le))}")
