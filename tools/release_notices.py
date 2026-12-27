#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Notice files, archive locations and exact-byte checks shared by the release packagers."""
import argparse
from html import escape
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import quote
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
WEB_SDK = {
    "LICENSES/Emscripten.txt": "emscripten-LICENSE.txt",
    "LICENSES/musl.txt": "musl-COPYRIGHT.txt",
}
XML_NOTICES = {
    "libxml2-Copyright.txt": ("Copyright", "Copyright"),
    "libxml2-dict.txt": ("dict.c", "dict.c.txt"),
    "libxml2-list.txt": ("list.c", "list.c.txt"),
    "libxml2-timsort.txt": ("timsort.h", "timsort.h.txt"),
}
LICENSE_TEXTS = (
    "Apache-2.0.txt", "CC-BY-SA-2.5.html",
    "Compiler-RT-LLVM.txt", "CascadiaCode-OFL-1.1.txt",
    "DejaVu-Bitstream-Vera.txt", "GCC-Runtime-Library-Exception.txt", "GPL-2.txt",
    "GPL-3.0.txt", "GUST-FONT-LICENSE.txt", "MinGW-w64-runtime.txt",
    "Inconsolata-OFL-1.1.txt", "JetBrainsMono-OFL-1.1.txt", "LPPL-1.3c.txt",
    "OFL-1.1.txt", "Spleen-BSD-2-Clause.txt", "Terminus-OFL-1.1.txt",
)
FONT_NOTICES = {
    "TeX-Gyre-Heros.txt": "third_party/tex-gyre-heros/README-TeX-Gyre-Heros.txt",
    "Jost-OFL.txt": "third_party/jost/OFL.txt",
    "Keycap-fonts.txt": "third_party/fonts/README.md",
    "Default-face-artwork.txt": "pacs/adaptive/README.md",
}
APP_EXTRA = {
    "TeX-Gyre-Termes.txt": "third_party/tex-gyre-termes/README-TeX-Gyre-Termes.txt",
    "DejaVu.txt": "third_party/dejavu/LICENSE",
    "HPprinter-provenance.txt": "third_party/hpprinter/README.md",
    "HP75-screen-fonts.txt": "third_party/hp75-screen-fonts/README.md",
    "lodepng-license-and-header.txt": "third_party/lodepng/lodepng.h",
    "stb-truetype.txt": "third_party/stb/stb_truetype.h",
    "Panamatik.txt": "third_party/panamatik/LICENSE.txt",
    "Panamatik-firmware.txt": "third_party/panamatik/README.md",
    "Emu71-LIF.txt": "third_party/emu71plus-lif/README.md",
    "Voyager-back-labels.txt": "third_party/back-labels/README.md",
    "Back-label-sources.txt": "doc/native/back-labels-sources.txt",
    "Card-art-sources.txt": "pacs/card-art/README.md",
    "Android-menu-icon.txt": "android/app/src/main/res/drawable/ic_more_vert.xml",
    "HP-01-ROM.txt": "doc/native/hp01-sources.md",
    "HP-10-ROM.txt": "ncd/10/README.md",
    "HP-12C-ROM.txt": "ncd/12c/README.md",
    "HP-15C-ROM.txt": "ncd/15c/README.md",
    "HP-16C-ROM.txt": "ncd/16c/README.md",
    "HP-16C-extended-ROM.txt": "ncd/16c-extended/README.md",
    "HP-41-modules.txt": "roms/41-modules/README.md",
    "HP-75-ROMs.txt": "roms/hp75/README.md",
}
CLASSIC_UPSTREAM = {
    "COPYING": "nonpareil-0.78/COPYING",
    "CREDITS": "nonpareil-0.78/CREDITS",
    "COPYING-upstream": "classic/COPYING",
    "CREDITS-upstream": "classic/CREDITS",
    "GPL-2.txt": "classic/LICENSES/GPL-2.txt",
}


def app_sources(root):
    """Map the packaged names to their original files, before formatting any index."""
    files = {name: name for name in ("COPYING", "CREDITS", "LICENSING.md")}
    files.update({f"LICENSES/{name}": f"LICENSES/{name}" for name in LICENSE_TEXTS})
    files.update({path.relative_to(root).as_posix(): path.relative_to(root).as_posix()
                  for path in sorted((root / "LICENSES").glob("*")) if path.is_file()})
    files.update({"LICENSES/" + name: path for name, path in (FONT_NOTICES | APP_EXTRA).items()})
    files.update({"LICENSES/" + name: "third_party/libxml2-notices/" + copy
                  for name, (_, copy) in XML_NOTICES.items()})
    for path in sorted((root / "pacs").glob("programs-*/README.md")):
        files[f"LICENSES/{path.parent.name}.txt"] = path.relative_to(root).as_posix()
    return files


def file_bytes(value):
    return value if isinstance(value, bytes) else value.read_bytes()


class LegalCode(HTMLParser):
    def __init__(self, document):
        super().__init__()
        self.depth = 0
        self.text = []
        self.feed(document)

    def handle_starttag(self, tag, attrs):
        if tag == "div" and (self.depth or ("id", "legal-code-body") in attrs):
            self.depth += 1

    def handle_endtag(self, tag):
        if self.depth and tag in ("div", "p", "li"):
            self.text.append("\n")
        if self.depth and tag == "div":
            self.depth -= 1

    def handle_data(self, data):
        if self.depth:
            self.text.append(data.replace("\n", " "))

    def plain_text(self):
        return "\n\n".join(paragraph for line in "".join(self.text).splitlines()
                           if (paragraph := " ".join(line.split()))) + "\n"


def license_index(files, *, android):
    sections = []
    catalog = []
    previews = {}
    for name, source in sorted(files.items()):
        local = name.removeprefix("LICENSES/") if name.startswith("LICENSES/") else "../" + name
        label = name.removeprefix("LICENSES/").removesuffix(".txt").removesuffix(".html")
        text = file_bytes(source).decode("utf-8")
        view = name
        if name == "LICENSES/CC-BY-SA-2.5.html":
            text = LegalCode(text).plain_text()
            if "Creative Commons" not in text or "License Grant" not in text:
                raise ValueError("The Creative Commons legal code could not be read")
            if android:
                view = "LICENSES/CC-BY-SA-2.5-display.txt"
                previews[view] = text.encode()
        body = escape(text).replace("\r", "&#13;")
        sections.append(f'<details><summary>{escape(label)}</summary>'
                        f'<a href="{quote(local)}">Open original file</a>'
                        f'<pre><span>{body}</span></pre></details>')
        if android:
            catalog.append(f"{label}\t{view}\n")
    html = ('<!doctype html>\n<meta charset="utf-8">\n<title>Nonpareil+ licenses and credits</title>\n'
            '<style>body{font:1rem system-ui;margin:2rem auto;padding:0 1rem;max-width:52rem}'
            'details{margin:.7rem 0}pre{white-space:pre-wrap;overflow-wrap:anywhere}</style>\n'
            '<h1>Nonpareil+ licenses and credits</h1>\n')
    if android:
        previews["LICENSES/catalog.tsv"] = "".join(catalog).encode()
    return {"LICENSES/index.html": (html + "\n".join(sections) + "\n").encode(), **previews}


def app_notices(platform, root=ROOT, web_build=None):
    files = {name: root / path for name, path in app_sources(root).items()}
    if platform == "web":
        files.update({name: web_build / path for name, path in WEB_SDK.items()})
    # The stb header ends in its complete dual-license comment.
    header = files["LICENSES/stb-truetype.txt"].read_bytes()
    comment = header[header.rindex(b"/*"):]
    if b"ALTERNATIVE A - MIT License" not in comment or b"ALTERNATIVE B" not in comment:
        raise ValueError("Expected the complete stb_truetype dual-license block")
    files["LICENSES/stb-truetype.txt"] = comment
    return files | license_index(files, android=platform == "android")


def source_notices(root, xml):
    files = {path: root / path for path in app_sources(root).values()}
    files.update({f"third_party/libxml2/{original}": xml / original
                  for original, _ in XML_NOTICES.values()})
    return files


def check_libxml(root, xml):
    for original, snapshot in XML_NOTICES.values():
        exact = (xml / original).read_bytes()
        if original != "Copyright":
            end = exact.index(b"*/", exact.index(b"/*", 2) if original == "timsort.h" else 0)
            exact = exact[:end + 2] + b"\n"
        if (root / "third_party/libxml2-notices" / snapshot).read_bytes() != exact:
            raise ValueError(f"libxml2 notice snapshot differs from {original}")


def pac_sources(pac):
    if pac == "classic":
        return {"LICENSES/CC-BY-SA-2.5.html": "LICENSES/CC-BY-SA-2.5.html"}
    if pac == "photo":
        return {"COPYING": "COPYING", "CREDITS": "CREDITS", "GPL-2.txt": "LICENSES/GPL-2.txt",
                **{"LICENSES/" + name: path for name, path in FONT_NOTICES.items()},
                **{name: name for name in ("LICENSES/GUST-FONT-LICENSE.txt", "LICENSES/LPPL-1.3c.txt",
                                           "LICENSES/DejaVu-Bitstream-Vera.txt")},
                "LICENSES/DejaVu.txt": "third_party/dejavu/LICENSE"}
    return {}


def pac_notices(pac, root=ROOT, upstream=None):
    files = {name: root / path for name, path in pac_sources(pac).items()}
    if pac == "classic" and upstream is not None:
        files.update({name: upstream / path for name, path in CLASSIC_UPSTREAM.items()})
    return files


def verify_archive(archive, expected, prefix=""):
    """Check the finished archive rather than just the directory fed into its writer."""
    with ZipFile(archive, metadata_encoding="utf-8") as bundle:
        names = bundle.namelist()
        for name, source in expected.items():
            member = prefix + name
            if names.count(member) != 1:
                raise ValueError(f"{archive.name}: missing or duplicate notice {member}")
            if bundle.read(member) != file_bytes(source):
                raise ValueError(f"{archive.name}: notice differs from source: {member}")


def stage(dest, files):
    for name, source in files.items():
        target = dest / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(file_bytes(source))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=("android", "web"))
    parser.add_argument("dest", type=Path)
    parser.add_argument("--web-build", type=Path)
    args = parser.parse_args()
    stage(args.dest, app_notices(args.platform, ROOT, args.web_build))


if __name__ == "__main__":
    main()
