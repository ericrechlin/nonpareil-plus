#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-41 Users' Library books: build and check pacs/programs-ul-41/<book>.

  ul_41.py build <book>        compile every NN Title.txt to NN Title.raw
  ul_41.py check <book|all>    assemble temporary RAW files; the ROM lists each program back as its
                               listing; the keyed entry compiles the same bytes; every script runs
  ul_41.py page <book> <n>     render PDF page n of the book's scan (prints the PNG path)
  ul_41.py pages <book>        which PDF pages hold listings / instructions / examples (OCR hints)

Run from the repository root after building build/native-small (np-hp41-listing, np-hp41-keyed,
np-program-loader-test) and preparing build/all-calculators.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BOOKS = ROOT / "pacs/programs-ul-41"
BUILD = ROOT / "build/native-small"
CALC = ROOT / "build/all-calculators"
KML = CALC / "41cv/41cv.kml"
sys.path.insert(0, str(Path(__file__).resolve().parent))
from hp41_raw_compile import compile_listing, load_table, load_xrom, CompileError  # noqa: E402
from hp41_raw_keyed import key_program, main as check_keyed  # noqa: E402

HERE = Path(__file__).resolve().parent


def modules_of(script):
    """The module: lines of the script that names this program's RAW file."""
    return [m for m in re.findall(r"^module:\s*(\S+)", script.read_text(), re.M)]


def compile_one(lst):
    return compile_listing(lst.read_text(encoding="utf-8"), load_table(HERE / "hp41_opcodes.tsv"),
                           load_xrom(HERE / "hp41_xrom_names.tsv"))


def book_dirs(arg):
    if arg == "all":
        return sorted(p for p in BOOKS.iterdir() if p.is_dir())
    p = BOOKS / arg
    if not p.is_dir():
        raise SystemExit(f"no book {arg} under {BOOKS}")
    return [p]


def cmd_build(book):
    for lst in sorted(book.glob("*.txt")):
        raw = lst.with_suffix(".raw")
        raw.write_bytes(compile_one(lst))
        print(f"{raw.relative_to(ROOT)}: {raw.stat().st_size} bytes")
    return 0


def cmd_check(book, tools=BUILD, key=key_program, emit=print):
    with tempfile.TemporaryDirectory() as temp:
        return check_listings(book, Path(temp), tools, key, emit)

def check_listings(book, temp, tools, key, emit):
    bad = 0
    mods_dir = CALC / "modules"
    scripts = list(book.glob("*.script"))
    for lst in sorted(book.glob("*.txt")):
        raw = temp / lst.with_suffix(".raw").name
        try:
            fresh = compile_one(lst)
        except CompileError as e:
            emit(f"{lst.name}: {e}")
            bad += 1
            continue
        raw.write_bytes(fresh)
        mods = []
        kml = KML
        has_script = any(re.search(rf"^raw:\s*{re.escape(lst.name)}\s*$", x.read_text(), re.M) for x in scripts)
        if not has_script:               # no script of its own: plug the modules a listing may name
            kml = CALC / ("41cx/41cx.kml" if len(fresh) > 300 else "41cv/41cv.kml")   # the 41CX takes a long program
            mods = [str(mods_dir / m) for m in ("82143a.mod", "EXT-FUNS.MOD", "CARD-RDR.MOD")]
            if kml == KML:
                mods.append(str(mods_dir / "TIME.MOD"))      # TIME.MOD cannot be plugged on the 41CX
        for s in scripts:
            if re.search(rf"^raw:\s*{re.escape(lst.name)}\s*$", s.read_text(), re.M):
                mods = [str(mods_dir / m) for m in modules_of(s)]
                sz = re.search(r"^xeq:\s*SIZE\s*\n\s*keys:\s*(\d+)\s*(?:=>.*)?$", s.read_text(), re.M)
                if sz:        # the import follows the SIZE the example keys; the listing check only needs room for the program
                    mods = ["size=000"] + mods   # the listing check only needs room for the program
                mm = re.search(r"^model:\s*(\S+)", s.read_text(), re.M)
                if mm:                      # a long program needs the model its script names (41cx)
                    kml = CALC / mm.group(1) / f"{mm.group(1)}.kml"
                break
        r = subprocess.run([sys.executable, str(HERE / "hp41_raw_check.py"), str(tools / "np-hp41-listing"),
                            str(kml), str(lst), str(raw), *mods], capture_output=True, text=True)
        if r.returncode:
            bad += 1
            emit(f"{lst.name}: hp41_raw_check.py\n{r.stdout}{r.stderr}")
        keyed_lines = []
        if check_keyed(tools / "np-hp41-keyed", kml, lst, raw,
                       *(m for m in mods if not m.startswith("size=")), key=key, emit=keyed_lines.append):
            bad += 1
            emit(f"{lst.name}: hp41_raw_keyed.py\n" + "\n".join(keyed_lines))
    r = subprocess.run([str(tools / "np-program-loader-test"), str(CALC), "--listings", str(book)],
                       capture_output=True, text=True)
    fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
    if r.returncode or fails:
        bad += 1
        emit("\n".join(fails) or r.stdout[-2000:])
    nscripts = len(scripts)
    emit(f"{book.name}: {len(list(book.glob('*.txt')))} listing(s), {nscripts} script(s), {'FAILED' if bad else 'ok'}")
    return 1 if bad else 0


def cmd_page(book, n):
    d = ROOT / "pacs/manuals-ul-41"
    pdfs = sorted(d.glob(f"hp41-ul-{book}-*.pdf")) or sorted(d.glob(f"hp41-ul-{book}.pdf")) or \
        sorted(d.glob(f"*{book}*.pdf"))
    if not pdfs:
        raise SystemExit(f"no scan matching {book} in pacs/manuals-ul-41")
    out = Path(tempfile.gettempdir()) / f"ul41-{book}-{n}"   # honours TMPDIR
    subprocess.run(["pdftoppm", "-r", "130", "-f", n, "-l", n, "-singlefile", "-png", str(pdfs[0]), str(out)], check=True)
    print(str(out) + ".png")
    return 0


def cmd_pages(book):
    """Which PDF pages hold listings, instructions and examples (from the OCR text layer)."""
    d = ROOT / "pacs/manuals-ul-41"
    pdfs = sorted(d.glob(f"hp41-ul-{book}-*.pdf")) or sorted(d.glob(f"hp41-ul-{book}.pdf"))
    if not pdfs:
        raise SystemExit(f"no scan for {book}")
    n = int(re.search(r"Pages:\s+(\d+)", subprocess.run(["pdfinfo", str(pdfs[0])], capture_output=True, text=True).stdout).group(1))
    marks = {"Program Listing": "listing", "User Instructions": "instructions", "Example": "example",
             "Program Description": "description", "Contents": "contents"}
    for i in range(1, n + 1):
        t = subprocess.run(["pdftotext", "-f", str(i), "-l", str(i), str(pdfs[0]), "-"], capture_output=True, text=True).stdout
        kinds = [v for k, v in marks.items() if k.lower() in t.lower()]
        print(f"pdf page {i}: {', '.join(kinds) if kinds else '-'}")
    return 0


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    cmd, arg = argv[1], argv[2]
    if cmd == "build":
        return max(cmd_build(b) for b in book_dirs(arg))
    if cmd == "check":
        return max(cmd_check(b) for b in book_dirs(arg))
    if cmd == "pages":
        return cmd_pages(arg)
    if cmd == "page" and len(argv) == 4:
        return cmd_page(arg, argv[3])
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
