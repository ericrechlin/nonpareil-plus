# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the Wand's reference column with local copies of the primary tables.

See doc/native/v41-card-wand.md for the editions, URLs and filenames. No network
or third-party modules required. Run test_wand_constants.py for the scan column.
"""
import argparse
from collections import Counter
import csv
from decimal import Decimal as D
import html
from pathlib import Path
import re

TABLE = Path(__file__).resolve().parents[1] / "native/hp41_constants.inc"


def plain(markup):
    return " ".join(html.unescape(re.sub(r"<[^>]+>", "", markup)).split())


def rows(page):
    for row in re.findall(r"<tr\b[^>]*>(.*?)</tr>", page, re.S | re.I):
        yield re.findall(r"<td\b[^>]*>(.*?)</td>", row, re.S | re.I)


def atomic(folder):
    def weights(file):
        page = (folder / file).read_text(encoding="utf-8")
        assert "Standard Atomic Weights 2024" in page
        for row in rows(page):
            if len(row) < 4 or not plain(row[0]).isdigit():
                continue
            symbol, name, number = map(plain, row[1:4])
            if number != "—":
                yield f"{name.capitalize()} ({symbol})", number.replace(" ", "")

    short = dict(weights("abridged.html"))
    result = {}
    for name, full in weights("atomic-weights.html"):
        if full.startswith("["):
            result[name] = ("ABRIDGED24", D(short[name].split("±")[0]))
        else:
            result[name] = ("CIAAW24", D(full.split("(")[0]))
    return result


def physical(folder, pi):
    text = (folder / "codata.txt").read_text(encoding="ascii")
    assert "2022 CODATA adjustment" in text
    entries = {s[:60].strip().lower(): (s[60:85].replace(" ", ""), s[110:].strip() or "1")
               for s in text.splitlines() if len(s) >= 85}

    def exact(key):
        return D(entries[key][0])

    # NIST marks truncated expansions with "...". Recover guard digits from
    # the exact SI definitions and also check the published leading digits.
    h, c = exact("planck constant"), exact("speed of light in vacuum")
    e, k = exact("elementary charge"), exact("boltzmann constant")
    na = exact("avogadro constant")
    derived = {"conductance quantum": 2*e*e/h, "reduced planck constant": h/(2*pi),
               "faraday constant": na*e, "molar gas constant": na*k,
               "stefan-boltzmann constant": 2*pi**5*k**4/(15*h**3*c**2)}
    for key, full in derived.items():
        printed, unit = entries[key]
        prefix = D(printed.replace("...", ""))
        assert "..." in printed and prefix <= full < prefix + D(1).scaleb(prefix.as_tuple().exponent), key
        entries[key] = (full if key in ("faraday constant", "molar gas constant") else guard(full), unit)
    return entries


def guard(number):
    return D(format(number, ".15g"))


def math_values(folder):
    page = (folder / "math.html").read_text(encoding="utf-8")

    def expansion(index):
        alt = re.search(r'altimg="E%d.png"[^>]*alttext="[^=]+=([^"]+)"' % index, page)[1]
        return D(alt.replace(r"\;", "").split(r"\ldots")[0])

    pi = expansion(1)
    result = {"Pi": pi, "Euler's number e": expansion(3), "Euler-Mascheroni constant": expansion(4),
              "Two pi": guard(pi*2), "Half pi": guard(pi/2),
              "Degrees to radians": guard(pi/180), "Radians to degrees": guard(180/pi)}
    roots = {f"Square root of {i}": guard(D(i).sqrt()) for i in (2, 3, 5)}
    roots["Golden ratio"] = guard((1+D(5).sqrt())/2)
    logs = {"ln 2": guard(D(2).ln()), "ln 10": guard(D(10).ln()), "log10 e": guard(1/D(10).ln())}
    return {"DLMF": result, "SQRT": roots, "LOG": logs}


def factors(folder, gravity):
    # SP 811 B.8 prints exact factors in bold. Do not use its rounded
    # seven-digit entries for the pound, ounce or US gallon.
    exact = {}
    for row in rows((folder / "units.html").read_text(encoding="utf-8")):
        if len(row) == 4 and all("<strong>" in field for field in row[2:]):
            left, right, digits, power = map(plain, row)
            exact[left, right] = (digits + power).replace(" ", "")
    names = {
        "Inch": ("inch (in)", "centimeter (cm)"), "Foot": ("foot (ft)", "meter (m)"),
        "Yard": ("yard (yd)", "meter (m)"), "Mile": ("mile (mi)", "kilometer (km)"),
        "Nautical mile": ("mile, nautical 20", "meter (m)"),
        "Mile per hour": ("mile per hour (mi/h)", "meter per second (m/s)"),
        "Hectare": ("hectare (ha)", "square meter (m2)"),
        "Imperial gallon": ("gallon [Canadian and U.K. (Imperial)] (gal)", "liter (L)"),
        "Metric ton": ('tonne (called "metric ton" in U.S.) (t)', "kilogram (kg)"),
        "Bar": ("bar (bar)", "pascal (Pa)"), "Erg": ("erg (erg)", "joule (J)"),
        "Thermochemical calorie": ("calorieth (calth) 10", "joule (J)"),
        "Kilowatt hour": ("kilowatt hour (kW · h)", "joule (J)"),
        "Minute": ("minute (min)", "second (s)"), "Hour": ("hour (h)", "second (s)"),
        "Day": ("day (d)", "second (s)"),
    }
    si = {name: D(exact[key]) for name, key in names.items()}
    si["Foot per second"] = D(exact["foot per second (ft/s)", "meter per second (m/s)"]) * si["Hour"] / 1000
    uk = plain((folder / "weights.xml").read_text(encoding="utf-8")).replace(" ", "")
    pound = D(re.search(r"POUND[^0-9]{0,12}([0-9.]+)kilogram", uk)[1])
    assert "1/16pound" in uk
    us = plain((folder / "gallon.xml").read_text(encoding="utf-8"))
    inches = D(re.search(r"Gallon or wine gallon.*?([0-9]+) cubic inches", us)[1])
    return {"SP811": si, "UK1985": {"Pound": pound, "Ounce": pound*1000/16},
            "UK1985_CODATA22_SP811": {"Pound-force per square inch": guard(pound*gravity/(si["Inch"]/100)**2)},
            "CFR27": {"US liquid gallon": inches*si["Inch"]**3/1000}}


def check(folder):
    tables = math_values(folder)
    constants = physical(folder, tables["DLMF"]["Pi"])
    tables.update(factors(folder, D(constants["standard acceleration of gravity"][0])))
    atoms = atomic(folder)
    counts = Counter()
    for row in TABLE.read_text(encoding="utf-8").splitlines():
        if not row.startswith("VALUE("):
            continue
        source, name, unit, value, _ = next(csv.reader([row[6:-1]], skipinitialspace=True))
        if source == "CODATA22":
            expected, symbol = constants[name.lower()]
            assert symbol == unit, (name, symbol, unit)
        elif source in ("CIAAW24", "ABRIDGED24"):
            kind, expected = atoms.pop(name)
            assert source == kind and unit == "1", row
        else:
            expected = tables[source].pop(name)
        assert D(value) == D(expected), (name, value, expected)
        counts[source] += 1
    assert not atoms and not any(tables.values()), (atoms, tables)
    print("PASS", sum(counts.values()), "Wand reference values", dict(counts))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="Directory containing the downloaded source tables")
    check(parser.parse_args().folder)
