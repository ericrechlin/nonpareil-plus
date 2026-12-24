# SPDX-License-Identifier: GPL-2.0-or-later
"""Precision rules for the model pairs calibrated by the ROM replay probes."""

from decimal import Decimal, ROUND_DOWN, ROUND_HALF_UP
from pathlib import PurePosixPath
import re

from hp65_audit_report import numeric, sexagesimal_seconds

TOPCAT = ("67", "97")
SPICE_STATS = ("33c", "33e")
WOODSTOCK = ("19c", "29c")
VOYAGER_SCI = ("11c", "15c", "15c-192")
HP41 = ("41-bundled", "41-reader", "41cx")

# Parts 5 and 6 recovered the extra digits by reading X or changing the
# display. Apply these limits only when both readouts show an exponent.
SCI_DIGITS = {
    **{(s, t): 7 for s in (*WOODSTOCK, *TOPCAT, "95c") for t in VOYAGER_SCI},
    **{(s, t): 8 for s in (*TOPCAT, "65", "95c") for t in HP41},
    **{("95c", t): 8 for t in WOODSTOCK},
    ("95c", "34c"): 7,
}
SCI = re.compile(r"([+-]?\d\.\d+)(?:\s+|[Ee])([+-]?\d{2,3})|([+-]?\d\.\d+)([+-]\d{2})")
COMPACT = re.compile(r"([+-]?\d\.\d{2,9})(\d{2})")
COMPACT_CHECKPOINTS = {
    "EE1-15A.prog": (1, 2, 3, 4),
    "EE2-07A.prog": (1, 2),
    "EE2-08A.prog": (1, 2, 3, 4),
    "Math2-03A.prog": (4,),
    "MD1-07A.prog": (1, 2, 3),
}


def scientific(text):
    match = SCI.fullmatch(text.strip())
    if match:
        mantissa, exponent = match.groups()[:2] if match[1] else match.groups()[2:]
        return Decimal(mantissa).scaleb(int(exponent)), len(mantissa.split(".")[1]) + 1
    return None, 0


def unit(value):
    return Decimal(1).scaleb(value.as_tuple().exponent)


def rounded_to(value, display):
    return value.quantize(unit(display), rounding=ROUND_HALF_UP) == display


def precision_only(source_model, target_model, program, checkpoint, source, target, expected):
    """Identify an additional precision match after the published check failed."""
    pair = source_model, target_model
    name = PurePosixPath(program).name
    x, y = numeric(source), numeric(target)
    if x is None or y is None or not x or not y or x.is_signed() != y.is_signed():
        return ""

    # Classic SCI fills the positive-exponent gap on these cards. Other
    # Classic decimal readouts can contain the same number of digits.
    if (source_model == "65" and target_model in ("41-reader", "41-bundled") and
            name in ("EE1-01A.prog", "STD-06A.prog") and source == expected and
            (compact := COMPACT.fullmatch(source))):
        mantissa, exponent = compact.groups()
        decoded = Decimal(mantissa).scaleb(int(exponent))
        if abs(decoded - y) <= unit(decoded) / 2:
            return "Classic compact exponent"

    if (source_model == "65" and target_model in ("41-reader", "41-bundled") and
            checkpoint in COMPACT_CHECKPOINTS.get(name, ()) and source == expected and
            (compact := COMPACT.fullmatch(source))):
        mantissa, exponent = compact.groups()
        decoded = Decimal(mantissa).scaleb(int(exponent))
        displayed, digits = scientific(target)
        if digits and displayed.adjusted() == decoded.adjusted() and (
                rounded_to(decoded, displayed) or decoded.quantize(unit(displayed), rounding=ROUND_DOWN) == displayed):
            return "Classic compact exponent"

    # H.MS readouts are base 60. NAV1-21A, NAV1-22A and Aircraft Climb
    # report decimal distances or rates after the probed whole-second
    # conversion, so their tolerances are in the displayed result units.
    if source_model == "65" and target_model in (*HP41, *VOYAGER_SCI):
        if ((name == "Surv1-15A.prog" and checkpoint == 2) or
                (name == "Surv1-25A.prog" and checkpoint == 3 and target_model == "41-reader")):
            if abs(sexagesimal_seconds(x) - sexagesimal_seconds(y)) <= 1:
                return "whole-second H.MS"
        if ((name == "NAV1-21A.prog" and checkpoint in (1, 2)) or
                (name == "NAV1-22A.prog" and checkpoint == 2)):
            if abs(x - y) <= Decimal("0.03"):
                return "propagated H.MS rounding"
    if (source_model in TOPCAT and target_model == "65" and name == "10 Aircraft Climb.txt" and
            checkpoint == 4 and abs(x - y) <= Decimal("0.03")):
        return "propagated H.MS rounding"

    sx, source_digits = scientific(source)
    sy, target_digits = scientific(target)
    if source_digits and target_digits and sx.adjusted() == sy.adjusted():
        minimum = SCI_DIGITS.get(pair)
        if pair == ("65", "41-reader") and name in ("STD-18A.prog", "STD-19A.prog") and checkpoint == 1:
            # The two cards reach the same TAN with raw results two HP-65
            # last-place units apart. The reader truncates its SCI readout.
            if source_digits == 10 and target_digits == 8 and abs(sx - sy) < unit(sy):
                return "TAN accuracy and SCI truncation"
        if (source_model in TOPCAT and
                (("Anesthesia Vapor Pressure of " in name and target_model in (*VOYAGER_SCI, *HP41, "34c")) or
                 (target_model == "41-reader" and name in
                  ("09 Y-Delta Transform for L, R, or C.txt", "EE1-07B.xml", "MA-18A.xml")))):
            # Raw X and higher-precision SCI probes recover the mantissa.
            minimum = 4
        if minimum and source_digits > target_digits >= minimum:
            if rounded_to(sx, sy) or sx.quantize(unit(sy), rounding=ROUND_DOWN) == sy:
                return "scientific display precision"

    # Allow a coarser FIX/SCI display only for worked results where the
    # display-mode and X probes reproduced the full published value.
    if source_model in SPICE_STATS and target_model in ("25", "25c", "55"):
        fixed = ((name == "13 Chi Square.txt" and checkpoint == 5) or
                 (target_model != "55" and name in ("09 Angle Between.txt", "12 Angle Between.txt")
                  and checkpoint in (1, 2)))
    elif source_model == "34c" and target_model in TOPCAT:
        fixed = name == "04 Bearing Distance Intersections-book.txt" and checkpoint in (1, 2)
    elif source_model in TOPCAT and target_model in TOPCAT:
        fixed = ((name == "NAV-09.xml" and checkpoint in (1, 2)) or
                 (name == "NAV-10.xml" and checkpoint in (1, 2, 3, 4)))
    elif source_model == "95c" and target_model in (*WOODSTOCK, *VOYAGER_SCI, *SPICE_STATS,
                                                     "34c", "38c", "38e", "41cx", "12c"):
        fixed = name == "26 Inverse Normal Integral.txt" and checkpoint == 6
    else:
        fixed = False
    if fixed and unit(y) > unit(x) and rounded_to(x, y):
        return "probed display rounding"
    return ""
