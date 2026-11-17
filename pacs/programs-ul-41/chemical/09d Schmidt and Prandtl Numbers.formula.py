#!/usr/bin/env python3
"""09d Schmidt and Prandtl Numbers: no worked example, so the script lines are computed from the
documented equations (book page 58):  Pr = mu cp / k,  Sc = mu / (rho Dab).
Independent of the program.  Prints the documented values next to the lines for the script
(see the script: as printed the program does not return these values)."""
from math import floor, log10


def eng3(v):
    e = floor(log10(abs(v)))
    e3 = e - e % 3
    m = v / 10 ** e3
    digits = 3 if abs(m) < 10 else 2 if abs(m) < 100 else 1
    return f"{round(m, digits):.{digits}f}E{e3}"


mu, cp, k = 0.76e-3, 1.0, 0.34                 # Pr from mu, cp, k
print("xeq: PR                        => U")
print("keys: .76 EEX 3 CHS R/S        => CP")
print("keys: 1 R/S                    => K")
print("keys: .34 R/S                  => PR")
print(f"keys: R/S                      => PR={eng3(mu * cp / k)}")
mu, rho, Dab = 0.76e-3, 62.3, 0.01             # Sc from mu, rho, Dab
print("xeq: SC                        => U")
print("keys: .76 EEX 3 CHS R/S        => D")
print("keys: 62.3 R/S                 => Dab")
print("keys: .01 R/S                  => SC")
print(f"keys: R/S                      => SC={eng3(mu / (rho * Dab))}")
