#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the offline calculators from the shared model generators."""
import argparse
import base64
import csv
import gzip
import hashlib
import html
import io
import json
import re
import struct
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

from fontTools.ttLib import TTFont

from models import MODELS, engine_for, face_pages

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(ROOT / "tools"))
from voyager_ce import VARIANTS as CE_VARIANTS
from check_package_privacy import PATTERNS as PRIVACY_PATTERNS, TERMS_VARIABLE
from prepare_models import FIRMWARE, build_ncd, build_stock_ncd, default_faces, face_size
from back_pack import pack_back, read_back_art
from card_pack import pack_cards, runtime_files
from face_fonts import FROM_DEJAVU, face_text_font
from hp41_module_browser import header as mod_header, pages as mod_pages
from verify_android_assets import skin_files
from source_policy import libxml_source
from hp41_raw_compile import compile_line, compile_listing, load_table, load_xrom, strip_steps
from program_library import build as build_program_library, UL41_MODULES

MODELS.update(face_pages(CE_VARIANTS))
LOCATION = re.compile(rb'<loc addr="(0x[\da-fA-F]+|0[0-7]*|[1-9]\d*)" data="(0x[\da-fA-F]+|0[0-7]*|[1-9]\d*)"/>')
ROM_RUN = re.compile(rb'(?:' + LOCATION.pattern + rb'\s*)+')
HARDWARE_HEPAX = 7
OTHER_MODULES = {
    "41Z_BS_2X2.MOD": ("41Z Complex", ("LIBRARY4.MOD",)),
    "ADVT_1.MOD": ("Adventure Games 1", ()),
    "ADVT_2.MOD": ("Adventure Games 2", ()),
    "AECROM.MOD": ("AECROM", ()),
    "ASTRO10000.mod": ("ASTRO-10000", ()),
    "CCD.MOD": ("CCD", ()),
    "EXT-MEM.MOD": ("Extended Memory", ()),
    "HEP-MEM.MOD": ("HEPAX Memory Module 8K", ()),
    "HEP-2MEM.MOD": ("HEPAX Memory Module 16K", ()),
    "HepaxAdv.mod": ("HEPAX Advanced", ()),
    "HEPAX_4H.MOD": ("HEPAX-4H", ()),
    "LIBRARY4.MOD": ("Library 4", ()),
    "PPC.MOD": ("PPC ROM", ()),
    "SMATH44_4x4.MOD": ("SandMath", ("LIBRARY4.MOD",)),
    "SNDMATRX4_BS.MOD": ("SandMatrix", ("LIBRARY4.MOD", "SMATH44_4x4.MOD")),
    "VA-BOARD.MOD": ("Valentin Albillo’s Games ROM", ()),
}
MODULES_41C = {"MEM.MOD": ("Memory Module", ()), "QUADMEM.MOD": ("Quad Memory Module", ())}
MODULES_41C_CV = {"TIME.MOD": ("Time", ()), "EXT-FUNS.MOD": ("Extended Functions", ())}
BOOK_SCANS = {
    "hp25-applications": "hp25-apps-en.pdf",
    "hp19c29c-applications": "hp19c29c-apps-en.pdf",
    "hp19c29c-civil": "hp19c29c-sol-civil.pdf",
    "hp19c29c-electrical": "hp19c29c-sol-electrical.pdf",
    "hp19c29c-finance": "hp19c29c-sol-finance.pdf",
    "hp19c29c-games": "hp19c29c-sol-games.pdf",
    "hp19c29c-math": "hp19c29c-sol-math.pdf",
    "hp19c29c-mechanical": "hp19c29c-sol-mechanical.pdf",
    "hp19c29c-navigation": "hp19c29c-sol-navigation.pdf",
    "hp19c29c-statistics": "hp19c29c-sol-stat.pdf",
    "hp19c29c-student-engineering": "hp19c29c-sol-student.pdf",
    "hp33e-applications": "hp33e-apps-en.pdf",
    "hp33e-mathematics": "hp33e-math-en.pdf",
    "hp33e-statistics": "hp33e-stat-en.pdf",
    "hp33e-student-engineering": "hp33e-studenteng-en.pdf",
    "hp33e-surveying": "hp33e-survey-en.pdf",
    "hp34c-mathematics": "hp34c-math-en.pdf",
    "hp34c-statistics": "hp34c-stat-en.pdf",
    "hp34c-surveying": "hp34c-survey-en.pdf",
    "hp38e-lending": "hp37e38e-lending-en.pdf",
    "hp38e-marketing": "hp37e38e38c-marketing-en.pdf",
    "hp38e-personal-finance": "hp38e38c-finance-en.pdf",
    "ul41/appliedstat1": "hp41-ul-appliedstat1-fr.pdf",
}
LITERATURE = "https://literature.hpcalc.org/community/"


def number(text):
    return int(text, 8 if text.startswith(b"0") and not text.startswith(b"0x") else 0)


def pack_rom(ncd):
    """Move each contiguous run of ten-bit ROM words into one binary stream."""
    rom = bytearray()
    runs = []

    def replace(match):
        locations = [(number(addr), number(word)) for addr, word in LOCATION.findall(match[0])]
        start = locations[0][0]
        bits = count = 0
        for offset, (address, word) in enumerate(locations):
            if address != start + offset or not 0 <= word < 1024:
                raise ValueError("Unexpected ROM layout")
            bits |= word << count
            count += 10
            while count >= 8:
                rom.append(bits & 255)
                bits >>= 8
                count -= 8
        if count:
            rom.append(bits)
        runs.append([start, len(locations)])
        return f"<!--LITE-ROM-{len(runs) - 1}-->".encode()

    definition = ROM_RUN.sub(replace, ncd)
    if not runs or b"<loc " in definition:
        raise ValueError("Unexpected NCD location syntax")
    return definition, bytes(rom), runs


PRIVATE_TERMS = PRIVACY_PATTERNS.get("private term")
if PRIVATE_TERMS is None:
    print(f"pack: no private terms were given ({TERMS_VARIABLE} is not set); the pages are not checked against them.",
          file=sys.stderr)


def check_private_address(data, name):
    """Refuse text that holds one of the private terms in the file named by NP_PRIVACY_TERMS
    (see tools/check_package_privacy.py)."""
    if PRIVATE_TERMS is None:
        return
    text = html.unescape(data.decode("utf-8", errors="ignore")).encode()
    if PRIVATE_TERMS.search(data) or PRIVATE_TERMS.search(text):
        raise ValueError(f"Private reference in {name}")


def encoded(data, sizes, name):
    check_private_address(data, name)
    compressed = gzip.compress(data, mtime=0)
    result = base64.b64encode(compressed).decode("ascii")
    sizes[name] = dict(raw=len(data), gzip=len(compressed), base64=len(result))
    return result


def encode_engine(data, name):
    check_private_address(data, name)
    compressed = gzip.compress(data, mtime=0)
    # The RFC 1924 alphabet has one character that needs escaping in the
    # HTML payload. Use ':' in its place.
    encoded = base64.b85encode(compressed).decode("ascii").replace("<", ":")
    return encoded, dict(raw=len(data), compressed=len(compressed), base85=len(encoded))


def safe_script(text):
    if "</script" in text.lower():
        raise ValueError("Embedded script contains an HTML script end tag")
    return text


def notice(title, body):
    # An element inside pre protects an initial newline. A character reference
    # preserves carriage returns through the HTML parser.
    text = html.escape(body).replace("\r", "&#13;")
    return f"<details><summary>{html.escape(title)}</summary><pre><span>{text}</span></pre></details>"


def file_notice(name, title=None):
    return title or Path(name).name, (ROOT / name).read_bytes().decode("utf-8")


def comment_notice(path, title, *, last=False):
    source = path.read_bytes().decode("utf-8")
    start = source.rindex("/*") if last else source.index("/*")
    end = source.index("*/", start) + 2
    return title, source[start:end]


def verify_notices(encoded_notices, expected, model):
    body = gzip.decompress(base64.b85decode(encoded_notices.replace(":", "<"))).decode("utf-8")
    sections = re.findall(
        r"<details><summary>(.*?)</summary><pre><span>(.*?)</span></pre></details>", body, re.S)
    actual = [(html.unescape(title), html.unescape(text)) for title, text in sections]
    if actual != expected:
        raise ValueError(f"{model}: bundled notices differ from their sources")


def engine_notices(engine_dir, target):
    link_map = (engine_dir / (target + ".map")).read_text()
    simulator = [
        "Copyright 1995–2024 Eric L. Smith and contributors.",
        "Copyright 2026 Nonpareil+ contributors.",
        "Code from Nonpareil: GPL version 3 only. New code of Nonpareil+: GPL version 2 or later.",
    ]
    code_credits = (
        ("hp41_rom_display", "HP-41 program decoding and relocation: Copyright © 1989–2002 "
                             "Warren Furlow; DecodeUCByte © 2000 Leo Duran."),
        ("nut_arith_info_base", "Nut instruction mnemonics: V41 trace tables copyright © 2001 Zharkoi Oleg."),
    )
    simulator.extend(attribution for symbol, attribution in code_credits if symbol in link_map)
    hp75 = target == "np_lite_hp75_wasm"
    removed_symbols = ["blinky_install"]
    if hp75:
        simulator.extend((
            "Emu75: Copyright 2010–2026 J-F Garnier. HP-75 HP-IL core © 1997–2026 "
            "and printer interface © 1986–2026 J-F Garnier.",
            "ILPer drive and DOSLINK: Copyright 2008–2020 J-F Garnier and Christoph Giesselink.",
            "LIF volume support from Emu71+, GPL-2.0-or-later.",
        ))
        removed_symbols.append("np_hp75_screen_outline")
    else:
        removed_symbols.extend(("hp75_cold_start", "ilper_frame"))
    for removed in removed_symbols:
        if f":({removed})" in link_map:
            raise ValueError(f"{target} unexpectedly links {removed}")
    texts = [
        ("Simulator and renderer", "\n".join(simulator)),
        file_notice("LICENSES/GPL-2.txt"),
        file_notice("LICENSES/GPL-3.0.txt"),
        file_notice(engine_dir.resolve() / "np_lite_emscripten_license.txt", "Emscripten"),
        file_notice(engine_dir.resolve() / "np_lite_musl_license.txt", "musl libc"),
    ]
    if "libxml2.a(" in link_map:
        libxml = libxml_source(engine_dir, ROOT)
        texts.append(file_notice(libxml / "Copyright", "libxml2"))
        for name in ("dict.c", "list.c"):
            if f"libxml2.a({name}.o)" in link_map:
                texts.append(comment_notice(libxml / name, f"libxml2 {name}"))
    if "stbtt_" in link_map:
        texts.append(comment_notice(ROOT / "third_party/stb/stb_truetype.h", "stb_truetype", last=True))
    if "lodepng_" in link_map:
        texts.append(comment_notice(ROOT / "third_party/lodepng/lodepng.h", "LodePNG"))
    fonts = {name for name, symbols in {
        "Heros": ("np_card_font_heros", "np_hp41_keyboard_font_", "np_back_font_regular"),
        "Termes": ("np_card_font_variables",),
        "DejaVu": ("np_card_font_dejavu",),
    }.items() if any(symbol in link_map for symbol in symbols)}
    return texts, fonts


def model_notices(model, files, definition, engine):
    base = MODELS[model].get("base", model)
    shared, embedded_fonts = engine
    fonts = set(embedded_fonts)
    for filename, data in files.items():
        if "NonpareilHeros" in filename:
            fonts.add("Heros")
            with TTFont(io.BytesIO(gzip.decompress(base64.b64decode(data))), lazy=True) as font:
                if any(cp in font.getBestCmap() for cp in FROM_DEJAVU):
                    fonts.add("DejaVu")
    texts = list(shared)
    tags = ET.fromstring(definition)
    attribution = list(dict.fromkeys(
        " ".join(part.attrib[attr] for attr in ("copyright", "license") if part.get(attr))
        for part in tags.iter() if part.get("copyright") or part.get("license")))
    if model == "10":
        attribution.append("The HP-10 ROM is a reconstruction. See the firmware provenance below.")
        texts.append(file_notice("ncd/10/README.md", "HP-10 firmware provenance"))
    elif model == "95c":
        attribution.append("The HP-95C ROM is a reconstruction based on HP-97 and HP-67 firmware.")
    elif base == "80":
        attribution.append("Teenix's regular version." if model != base else "Based on US Patent 3,863,060.")
    elif model == "01":
        attribution.append("Production calculator firmware by Hewlett-Packard. "
                           "The production listing is documented in doc/native/hp01-sources.md.")
    else:
        attribution.append("Original calculator firmware by Hewlett-Packard.")
    if model == "75c":
        texts.append(file_notice("roms/hp75/README.md", "HP-75C firmware and ROM module provenance"))
        texts.append(file_notice("pacs/programs-hp75-lex/README.md", "HP-75 LEX file provenance"))
    texts.append(("Model definition and firmware", "\n".join(attribution)))
    art = "Artwork by the Nonpareil+ contributors."
    if MODELS[model].get("variant") == "ce":
        art += " Collector’s Edition lettering by Eric Rechlin."
    texts.append(("Default face", art))
    if "DejaVu" in fonts:
        texts.append(file_notice("LICENSES/DejaVu-Bitstream-Vera.txt"))
    gyre = fonts & {"Heros", "Termes"}
    if gyre:
        for font in sorted(gyre):
            texts.append(file_notice(
                f"third_party/tex-gyre-{font.lower()}/README-TeX-Gyre-{font}.txt", f"TeX Gyre {font}"))
        texts.append(file_notice("LICENSES/GUST-FONT-LICENSE.txt"))
        texts.append(file_notice("LICENSES/LPPL-1.3c.txt"))
    if "/NonpareilJost-01.ttf" in files:
        texts.append(file_notice("third_party/jost/OFL.txt", "Jost font"))
    if "/HPprinter.ttf" in files:
        texts.append(file_notice("third_party/hpprinter/README.md", "HP Printer font"))
    return texts


def module_notice_field(field):
    raw = field.split(b"\0", 1)[0]
    try:
        return raw.decode("utf-8")
    except UnicodeDecodeError:
        return raw.decode("latin-1")


def module_assets(model, sizes, reference):
    other = OTHER_MODULES | (MODULES_41C_CV if MODELS[model].get("base", model) != "41cx" else {})
    if model == "41c":
        other |= MODULES_41C
    folder = ROOT / "roms/41-modules"
    with (folder / "browser-catalog.tsv").open(encoding="utf-8") as catalog:
        next(catalog)
        bundled = [row for row in csv.DictReader(catalog, delimiter="\t") if row["available"] == "yes"]
    groups = {"HP application pacs": [], "Other modules": []}
    for row in bundled:
        name = row["file"]
        if row["kind"] == "HP" and (row["part"].startswith("00041-150") or name == "MATH.MOD"):
            label = row["name"].split(" ", 2)[2]
            groups["HP application pacs"].append((label, row, ()))
        elif name in other:
            label, requires = other[name]
            groups["Other modules"].append((label, row, requires))

    all_data = bytearray()
    modules = {}
    credits = []
    for group, rows in groups.items():
        for label, row, requires in sorted(rows, key=lambda item: item[0].casefold()):
            name = row["file"]
            data = (folder / name).read_bytes()
            if hashlib.sha256(data).hexdigest() != row["sha256"]:
                raise ValueError(f"{name} does not match the bundled module catalog")
            header = mod_header(data)
            pages = mod_pages(data)
            # HEPAX moves its ROM out of the port at power-on, exposing the
            # RAM page that shares the ROM's original address.
            port_pages = sum(p["page"] >= 8 and p["bank"] == 1 and
                             (p["ram"] or header["hardware"] != HARDWARE_HEPAX) for p in pages)
            modules[name] = dict(label=label, group=group, requires=requires, sha256=row["sha256"],
                                 ports=max(1, (1 + port_pages) // 2),
                                 offset=len(all_data), length=len(data))
            all_data.extend(data)
            if reference:
                (reference / "modules").mkdir(parents=True, exist_ok=True)
                (reference / "modules" / name).write_bytes(data)
            copyright_text = module_notice_field(data[135:235])
            terms = module_notice_field(data[235:435])
            author = row["author"] or ("Valentin Albillo" if name == "VA-BOARD.MOD" else "")
            lines = list(dict.fromkeys(filter(None, (author, copyright_text, terms))))
            if row["source"]:
                lines.append(row["source"])
            credits.append((label, "\n".join(lines)))

    missing = other.keys() - modules.keys()
    if missing:
        raise ValueError(f"Requested modules absent from catalog: {', '.join(sorted(missing))}")
    return dict(modules=modules, moduleBytes=encoded(all_data, sizes, "module_bundle")), credits


def stage_reference_face(reference, base, source, stem, variant):
    folder = reference / "faceplates" / f"{base}-{variant}"
    folder.mkdir(parents=True, exist_ok=True)
    kml = (source / f"{stem}.kml").read_text()
    (folder / f"{base}.kml").write_text(kml)
    for name in sorted(skin_files(kml, lambda file: (source / file).read_text())):
        (folder / name).write_bytes((source / name).read_bytes())
    return {"variant": variant, "files": sorted(p.name for p in folder.iterdir())}


def check_face(name, text):
    """The engines are built without turned text and "cap" items (NP_FACE_TURNS_AND_CAPS in native/face.h)."""
    for number, line in enumerate(text.splitlines(), 1):
        # '#' and a blank start a comment; '#RRGGBB' is a colour
        words = re.split(r"(?:^|\s)#(?=\s|$)", re.sub(r'"[^"]*"', '""', line))[0].split()
        if words[:1] == ["cap"] or ("text" in words and "angle" in words):
            raise ValueError(f"{name}:{number}: Nonpareil-Lite's engines cannot draw turned text or a cap's items. "
                             "Set NP_FACE_TURNS_AND_CAPS to 1 for them in native/face.h.")


def model_assets(model, tools, scratch, reference, reference_models):
    spec = MODELS[model]
    base = spec.get("base", model)
    firmware = spec.get("firmware", base)
    stem = f"{base}-{spec['variant']}" if "variant" in spec else base
    source, _ = default_faces()[base]
    ncd_dir = scratch / model
    if model == base:
        build_stock_ncd(model, ncd_dir, tools)
    else:
        build_ncd(firmware, ncd_dir, tools)
    ncd = (ncd_dir / f"{firmware}.ncd").read_bytes()
    kml = (source / f"{stem}.kml").read_text()
    if firmware != base and "variant" not in spec:
        # A firmware-only page uses the same face as the base model.
        kml = kml.replace("global\n", f'global\n\trom "{firmware}.ncd"\n', 1)
    face_lines = re.findall(r'^[ \t]*face[ \t]+"([^"]+)"[ \t]*$', kml, re.MULTILINE)
    expected = f"{stem}.face"
    if not face_lines or face_lines[0] != expected:
        raise ValueError(f"Unexpected default face for {model}")
    for other in face_lines[1:]:
        kml = re.sub(rf'^[ \t]*face[ \t]+"{re.escape(other)}"[ \t]*\n', "", kml, flags=re.MULTILINE)
    # Capricorn loads byte ROMs from the filesystem, beside its NCD.
    definition, rom, runs = (ncd, b"", []) if spec.get("hp75") else pack_rom(ncd)
    sizes = {"ncd_original": dict(raw=len(ncd), gzip=len(gzip.compress(ncd, mtime=0)))}
    files = {
        f"/{base}.kml": encoded(kml.encode(), sizes, "kml"),
        "/firmware.xml": encoded(definition, sizes, "ncd_metadata"),
        "/rom": encoded(rom, sizes, "rom_words"),
    }
    for name in sorted(skin_files(kml, lambda file: (source / file).read_text())):
        heros = rf"NonpareilHeros(?:-(?:Bold|Book|Medium))?-{re.escape(base)}\.ttf"
        if name != expected and name not in spec.get("fonts", ()) and not re.fullmatch(heros, name):
            raise ValueError(f"Review the asset and its license before embedding {name}")
        data = (source / name).read_bytes()
        if name.endswith(".face"):
            check_face(name, data.decode())
        if spec.get("hp75") and re.fullmatch(heros, name):
            # Lite has no keyboard overlays: leave their letters out of the HP-75's fonts.
            data = face_text_font(source / name, (source / expected).read_text()).read()
        files["/" + name] = encoded(data, sizes, name)
    if spec.get("hp75"):
        for rom in sorted((ncd_dir / "roms").glob("*.BIN")):
            if rom.name == "BASROM_D.BIN":
                continue  # The BASIC ROM is already in the 32 KB Version D image.
            files["/roms/" + rom.name] = encoded(rom.read_bytes(), sizes, rom.name)
    if spec.get("printer"):
        files["/HPprinter.ttf"] = encoded((ROOT / "web/HPprinter.ttf").read_bytes(), sizes, "HPprinter.ttf")
    module_fields, credits = module_assets(model, sizes, reference) if spec.get("modules") else ({}, [])
    if reference:
        firmware_dir = reference / "calculators" / base
        if base not in reference_models:
            if model == base:
                firmware_dir.mkdir(parents=True, exist_ok=True)
                (firmware_dir / f"{base}.ncd").write_bytes(ncd)
            else:
                build_stock_ncd(base, firmware_dir, tools)
            reference_models[base] = {
                "id": base, "title": MODELS[base]["title"], "stock": False, "default_skin": "adaptive",
                "firmware": [f"{base}.ncd"],
                "adaptive": stage_reference_face(reference, base, source, base, "adaptive"),
            }
        entry = reference_models[base]
        if firmware != base or base == "80":
            for name in FIRMWARE[base]:
                if f"{name}.ncd" in entry["firmware"]:
                    continue
                if name == firmware:
                    (firmware_dir / f"{name}.ncd").write_bytes(ncd)
                else:
                    build_ncd(name, firmware_dir, tools)
                entry["firmware"].append(f"{name}.ncd")
        if "variant" in spec:
            variant = stage_reference_face(reference, base, source, stem, spec["variant"])
            variant.update(display_label=spec["title"], rotation="Follows Rotation")
            entry.setdefault("appearance_variants", []).append(variant)
        if spec.get("hp75"):
            roms = firmware_dir / "roms"
            roms.mkdir(exist_ok=True)
            for rom in (ncd_dir / "roms").glob("*.BIN"):
                (roms / rom.name).write_bytes(rom.read_bytes())
            entry["roms"] = sorted(p.name for p in roms.iterdir())
    face = (source / expected).read_text()
    size = [int(value + .5) for value in face_size(source / expected)]
    compact = re.search(r"^compact[ \t]+\S+[ \t]+\S+[ \t]+(\S+)[ \t]+(\S+)", face, re.M)
    compact_size = None
    if compact:
        dimensions = list(map(float, compact.groups()))
        for axis, length in re.findall(r"^compact-collapse[ \t]+([xy])[ \t]+\S+[ \t]+(\S+)", face, re.M):
            dimensions["xy".index(axis)] -= float(length)
        compact_size = [int(value + .5) for value in dimensions]
    layout = dict(model=base, firmware=firmware if firmware != base else "stock", size=size, compact=compact_size)
    features = {key: spec[key] for key in ("programs", "printer", "watch", "card", "programSlots", "hp75") if key in spec}
    identity = {"firmware": firmware} if firmware != base else {}
    return dict(model=base, **identity, files=files, romRuns=runs, width=size[0], height=size[1],
                features=features, **module_fields), sizes, credits, ncd, layout


def compact_listing(source, model):
    """Extract the key-code column from the authored listings."""
    code = re.compile(r"[+-]?\d{1,2}|\.[\dA-Fa-f]|[A-Fa-f]\d?|[A-Fa-f][A-Fa-f]?", re.ASCII)
    rows = []
    for line in source.decode("utf-8-sig").splitlines():
        line = line.strip()
        step = re.match(r"^([A-Da-d]-)?\d+[.-]?\s+", line)
        if not step:
            continue
        comment = line.find("#")
        if model in ("16c", "16c-extended") and re.search(r"\bg #B\s", line):
            comment = line.find("#", comment + 2)
        body = line[step.end():] if comment < 0 else line[step.end():comment]
        user = re.search(r"(?:[\s,])u\s*$", body)
        if user:
            body = body[:user.start()]
        tokens = list(re.finditer(r"[^\s,]+", body))
        start = len(tokens)
        for i in range(len(tokens) - 1, -1, -1):
            if not code.fullmatch(tokens[i][0]):
                break
            start = i
            previous = tokens[i - 1].end() if i else 0
            gap = body[previous:tokens[i].start()]
            if " " * 2 in gap or "\t" in gap:
                break
        if start == len(tokens):
            raise ValueError(f"No key codes in {model} program step {line!r}")
        fields = [t[0] for t in tokens[start:]]
        if user:
            fields.append("u")
        if step[1]:
            fields.insert(0, step[1][0].upper())
        rows.append(" ".join(fields))
    return ("\n".join(rows) + "\n").encode()


def program_libraries():
    """Pack the archived listings into Lite's key-code and RAW payloads."""
    files = build_program_library(archive=True)
    root = ET.fromstring(files["library.xml"])
    opcodes = load_table(ROOT / "tools/hp41_opcodes.tsv")
    names = ROOT / "tools/hp41_xrom_names.tsv"
    xrom = load_xrom(names)
    # Identify which optional module provides each XROM instruction, including
    # explicitly numbered XROMs. The CX supplies some of these itself.
    module_xrom = {
        family: set(load_xrom(names, (family,)).values()) for family in (*UL41_MODULES, "cx")
    }
    libraries = {}
    listing_models = (MODELS.keys() | {firmware for _, firmware in CE_VARIANTS.values()}) - {"65", "67", "97"}
    for book in root:
        programs = {}
        for entry in book:
            model = entry.get("model")
            fmt = entry.get("format", "listing")
            title = entry.get("title")
            if entry.get("rev"):
                title += f" (Rev. {entry.get('rev')})"
            file = entry.get("file")
            source = files[file]
            if fmt == "hp41":
                text = source.decode("utf-8-sig")
                data = compile_listing(text, opcodes, xrom)
                pairs = set()
                for line in strip_steps([row.split(";", 1)[0].rstrip() for row in text.splitlines()]):
                    if not line.strip():
                        continue
                    code, _ = compile_line(line, opcodes, xrom)
                    if len(code) == 2 and 0xa0 <= code[0] <= 0xa7:
                        pairs.add(((code[0] & 7) * 4 + (code[1] >> 6), code[1] & 63))
                legacy = set().union(*(module_xrom[family] for family in UL41_MODULES))
                cx_only = bool(pairs & (module_xrom["cx"] - legacy))
                size = int(entry.get("size", "0"))
                declared = set(filter(None, entry.get("modules", "").split(",")))
                for target in ("41c", "41cv", "41cx"):
                    if target != "41cx" and cx_only:
                        continue
                    required = declared.copy()
                    for family, (filename, _) in UL41_MODULES.items():
                        if pairs & module_xrom[family]:
                            required.add(filename)
                    if target == "41cx":
                        required -= {"TIME.MOD", "EXT-FUNS.MOD"}
                    programs.setdefault(target, []).append(
                        (title, data, size, sorted(required), file))
            elif fmt == "listing" and model in listing_models:
                listing = (title, compact_listing(source, model), 0, [], file)
                programs.setdefault(model, []).append(listing)
                if model in CE_VARIANTS:
                    # Extended firmware also accepts listings for the original model.
                    _, extended = CE_VARIANTS[model]
                    programs.setdefault(extended, []).append(listing)
        for target, entries in programs.items():
            collection = libraries.setdefault(target, [])
            book_id = book.get("id")
            credit = book.get("credit")
            if book_id == "hp38e-real-estate":
                # The shared transcription archive includes two different books.
                for volume in (1, 2):
                    title = "HP-37E & HP-38E/38C Real Estate" + (" II" if volume == 2 else "") + " Applications"
                    link = LITERATURE + f"hp37e38e-realestate{'2' if volume == 2 else ''}-en.pdf"
                    collection.append((title, link, [e for e in entries if Path(e[-1]).name.startswith(str(volume))], credit))
            else:
                link = LITERATURE + BOOK_SCANS[book_id] if book_id in BOOK_SCANS else book.get("source")
                collection.append((book.get("title"), link, entries, credit))
    return libraries, files


def pack_library(model, books):
    """A length-prefixed UTF-8 table followed by contiguous step rows or RAW code."""
    data = bytearray()
    index = []
    dictionary = []
    codes = {}
    for title, source, programs, credit in books:
        entries = []
        for name, code, size, modules, _ in programs:
            if not model.startswith("41"):
                packed = bytearray()
                for row in code.decode("ascii").splitlines():
                    for token in row.split():
                        if token not in codes:
                            dictionary.append(token)
                            codes[token] = len(dictionary)
                        packed.append(codes[token])
                    packed.append(0)
                code = packed
            fields = [name, len(code)]
            if size or modules:
                fields.extend((size, modules))
            entries.append(fields)
            data.extend(code)
        index.append([title, source, entries, credit])
    metadata = json.dumps((dictionary, index), ensure_ascii=False, separators=(",", ":")).encode()
    return struct.pack("<I", len(metadata)) + metadata + data


def pack_hp75_library(files):
    books = []
    for book in ET.fromstring(files["library.xml"]):
        entries = []
        for entry in book.findall("program[@model='75c']"):
            path = entry.get("file")
            data = files[path]
            if entry.get("format") == "hp75":
                data = b"\n".join(line for line in data.splitlines() if re.match(rb"^\d{1,4} ", line))
            entries.append([entry.get("title"), entry.get("name"), Path(path).suffix,
                            base64.b64encode(data).decode("ascii")])
        if entries:
            books.append([book.get("title"), book.get("source"), book.get("credit"), entries])
    return json.dumps(books, ensure_ascii=False, separators=(",", ":")).encode()


def render_index(entries, title):
    families = {}
    for filename, label, family in sorted(entries):
        families.setdefault(family, []).append(
            f'<li><a href="{html.escape(filename)}">{html.escape(label)}</a></li>')
    sections = "\n".join(
        f'<section><h2>{html.escape(family)}</h2><ul>{"".join(links)}</ul></section>'
        for family, links in sorted(families.items()))
    return ((HERE / "index.html").read_text().replace("@MODELS@", sections)
            .replace("@TITLE@", html.escape(title)))


def model_index(models):
    return render_index(((f"{model}.html", MODELS[model]["title"], MODELS[model]["family"])
                         for model in models), "Nonpareil-Lite")


def minify(source, executable, *options):
    if executable is None:
        return source
    run = subprocess.run([str(executable.resolve()), *options], input=source, text=True,
                         encoding="utf-8", stdout=subprocess.PIPE, check=True)
    return run.stdout.strip()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tools", required=True, type=Path)
    parser.add_argument("--engines", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--reference-assets", type=Path)
    parser.add_argument("--models", nargs="+", choices=MODELS, default=list(MODELS))
    parser.add_argument("--terser", type=Path, help="minify the page scripts with this Terser executable")
    parser.add_argument("--csso", type=Path, help="minify the stylesheet with this CSSO executable")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    template = (HERE / "page.html").read_text()
    # The loading ring and the message of a failed download are the website's.
    website = (ROOT / "web/index.html").read_text()
    loading_style = re.search(r'<style id="face-loading-style">\n(.*?)\n</style>', website, re.S)[1]
    loading_frame = re.search(r"<!-- BEGIN FACE LOADING[^>]*-->\n(.*?)\n *<!-- END FACE LOADING -->", website, re.S)[1]
    loading_frame = re.sub(r"(<script>)(.*?)(</script>)", lambda match: match[1] + safe_script(
        minify(match[2], args.terser, "--compress", "--mangle")) + match[3], loading_frame, flags=re.S)
    raw_loading = (HERE / "loading.js").read_text()
    loading = safe_script(minify(raw_loading, args.terser, "--compress", "--mangle"))
    scripts = {name: (HERE / (name + ".js")).read_text()
               for name in ("page", "programs", "library", "modules", "cards", "rear", "hp75")}
    app = (ROOT / "web/app.js").read_text()
    scripts["floating"] = re.search(r"/\* BEGIN FLOATING.*?\n(?=/\* END FLOATING)", app, re.S)[0]
    # An HP-75C is stored packed as on the website.
    scripts["hp75"] += re.search(r"/\* BEGIN PACKED STATE.*?/\* END PACKED STATE \*/\n", app, re.S)[0]
    fragments = {name: (HERE / (name + ".html")).read_text()
                 for name in ("program-button", "programs", "module-button", "modules", "card-button", "rear-button", "rear", "hp75-button", "hp75")}
    module_panel, module_dialog = fragments["modules"].split('<dialog id="missing"', 1)
    module_dialog = '<dialog id="missing"' + module_dialog
    back_art = read_back_art(ROOT / "native/back_art.c")
    page_variants = {}
    styles = {}
    engines = {}
    has_cards = any(MODELS[model].get("card") for model in args.models)

    for target in sorted({engine_for(model) for model in args.models}):
        engine = safe_script((args.engines / (target + ".js")).read_text())
        wasm = (args.engines / (target + ".wasm")).read_bytes()
        encoded_wasm, wasm_sizes = encode_engine(wasm, target)
        engines[target] = (engine, encoded_wasm, dict(js=len(engine.encode()), wasm=wasm_sizes),
                           engine_notices(args.engines, target))
    if has_cards:
        card_sources, card_inventory = runtime_files()
        card_panel, card_dialog = (HERE / "cards.html").read_text().split('<dialog id="card-label-dialog"', 1)
        card_dialog = '<dialog id="card-label-dialog"' + card_dialog
        card_style = (HERE / "cards.css").read_text()
    libraries, library_files = program_libraries()
    report = {}
    reference_models = {}
    reference_modules = set()
    with tempfile.TemporaryDirectory(prefix="lite-", dir=args.output.resolve()) as scratch:
        for model in args.models:
            title = MODELS[model]["title"]
            assets, sizes, credits, ncd, layout = model_assets(model, args.tools.resolve(), Path(scratch), args.reference_assets, reference_models)
            report[model] = {"assets": sizes}
            base = assets["model"]
            library_model = assets.get("firmware", base)
            if library_model not in libraries:
                library_model = base
            has_library = library_model in libraries
            if has_library:
                assets["library"], sizes["program_library"] = encode_engine(
                    pack_library(library_model, libraries[library_model]), "program library")
            if args.reference_assets:
                reference_modules.update(assets.get("modules", {}))
            spec = MODELS[model]
            bundled_cards = bool(spec.get("card"))
            has_modules = bool(spec.get("modules"))
            has_programs = bool(spec.get("programs"))
            hp75 = bool(spec.get("hp75"))
            if hp75:
                assets["hp75Library"], sizes["program_library"] = encode_engine(
                    pack_hp75_library(library_files), "HP-75 library")
            target = engine_for(model)
            engine, assets["wasm"], engine_parts, notices = engines[target]
            parts = engine_parts.copy()
            model_licenses = model_notices(model, assets["files"], ncd, notices)
            about = "\n".join(notice(title, body) for title, body in model_licenses)
            if credits:
                about += "\n<h3>HP-41 modules</h3>\n" + "\n".join(
                    notice(title, body) for title, body in credits)
            card_licenses = []
            if bundled_cards:
                archive, card_licenses = pack_cards(model, card_sources, card_inventory)
                assets["cards"], sizes["card_library"] = encode_engine(archive, "card library")
                about += "".join(notice(title, body) for title, body in card_licenses)
            assets["notices"], parts["notices"] = encode_engine(about.encode(), "notices")
            verify_notices(assets["notices"], model_licenses + credits + card_licenses, model)
            print(f"{model}: verified {len(model_licenses) + len(credits) + len(card_licenses)} notices")
            has_rear = base in back_art or has_modules
            if base in back_art:
                archive = pack_back(base, back_art)
                assets["rear"], sizes["rear_label"] = encode_engine(archive, "rear label")
            page_key = has_programs, has_library, has_modules, bundled_cards, has_rear, hp75
            if page_key not in page_variants:
                included = ["page", "floating"] + [name for name, show in
                    zip(("programs", "library", "modules", "cards", "rear", "hp75"), page_key) if show]
                raw_page = "\n".join(scripts[name] for name in included)
                page_variants[page_key] = len(raw_page.encode()), minify(raw_page, args.terser, "--compress", "--mangle")
            raw_page_size, page = page_variants[page_key]
            values = dict(TITLE=title, ENGINE=engine, PAGE=safe_script(page),
                          FACESETUP=json.dumps(layout, separators=(",", ":")), LOADING=loading,
                          LOADINGSTYLE=loading_style, LOADINGFRAME=loading_frame,
                          STACKHIDDEN=" hidden" if base == "10" or hp75 else "",
                          HPSTYLE=(HERE / "hp75.css").read_text() if hp75 else "",
                          HPBUTTON=fragments["hp75-button"] if hp75 else "",
                          HPPANEL=fragments["hp75"] if hp75 else "",
                          PROGRAMBUTTON=fragments["program-button"] if has_programs else "",
                          PROGRAMPANEL=fragments["programs"] if has_programs else "",
                          MODULEBUTTON=fragments["module-button"] if has_modules else "",
                          MODULEPANEL=module_panel if has_modules else "",
                          MODULEDIALOG=module_dialog if has_modules else "",
                          CARDBUTTON=fragments["card-button"] if bundled_cards else "",
                          CARDPANEL=card_panel if bundled_cards else "",
                          CARDDIALOG=card_dialog if bundled_cards else "",
                          REARBUTTON=fragments["rear-button"] if has_rear else "",
                          REARPANEL=fragments["rear"].replace("@REARWIDTH@", "data-wide" if base in back_art else "") if has_rear else "",
                          CARDSTYLE="\n" + card_style.rstrip() if bundled_cards else "",
                          PAYLOAD=json.dumps(assets, separators=(",", ":")).replace("<", "\\u003c"))
            file = args.output / f"{model}.html"
            content = re.sub(r"@([A-Z]+)@", lambda match: values[match[1]], template)
            style = re.search(r"<style>(.*?)</style>", content, re.S)[1]
            if style not in styles:
                styles[style] = minify(style, args.csso, "--no-restructure")
            content = content.replace("<style>" + style + "</style>", "<style>" + styles[style] + "</style>", 1)
            sizes["page_js"] = dict(raw=raw_page_size + len(raw_loading.encode()),
                                    html=len(page.encode()) + len(loading.encode()))
            sizes["page_css"] = dict(raw=len(style.encode()), html=len(styles[style].encode()))
            check_private_address(content.encode(), file.name)
            file.write_text(content, encoding="utf-8")
            report[model]["wasm"] = parts | {"html": file.stat().st_size}
    if args.reference_assets:
        manifest = {"layout_version": 1, "models": list(reference_models.values()), "modules": sorted(reference_modules)}
        (args.reference_assets / "models.json").write_text(json.dumps(manifest, indent=2) + "\n")
    index = model_index(args.models)
    check_private_address(index.encode(), "index.html")
    (args.output / "index.html").write_text(index, encoding="utf-8")
    (args.output / "sizes.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
