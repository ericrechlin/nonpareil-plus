# SPDX-License-Identifier: GPL-2.0-or-later
"""Nonpareil-Lite calculators and the capabilities each page needs."""

MODELS = {
    "35": {"title": "HP-35", "family": "Classic"},
    "10": {"title": "HP-10", "family": "Printers", "printer": True},
    "15c": {"title": "HP-15C", "family": "Voyager", "programs": True},
    "41cx": {"title": "HP-41CX", "family": "HP-41", "programs": True, "modules": True},
    "01": {"title": "HP-01", "family": "Watch", "watch": True, "fonts": ("NonpareilJost-01.ttf",)},
    "29c": {"title": "HP-29C", "family": "Woodstock", "programs": True},
    "34c": {"title": "HP-34C", "family": "Spice", "programs": True},
    "97": {"title": "HP-97", "family": "Printers", "programs": True, "printer": True, "card": {"switch": 2, "write": 0, "extension": "xml"}},
    "10c": {"title": "HP-10C", "family": "Voyager", "programs": True, "continuous": True},
    "11c": {"title": "HP-11C", "family": "Voyager", "programs": True, "continuous": True},
    "12c": {"title": "HP-12C", "family": "Voyager", "programs": True, "continuous": True},
    "16c": {"title": "HP-16C", "family": "Voyager", "programs": True, "continuous": True},
    "21": {"title": "HP-21", "family": "Woodstock"},
    "22": {"title": "HP-22", "family": "Woodstock"},
    "25": {"title": "HP-25", "family": "Woodstock", "programs": True, "continuous": False},
    "25c": {"title": "HP-25C", "family": "Woodstock", "programs": True, "continuous": True},
    "27": {"title": "HP-27", "family": "Woodstock"},
    "31e": {"title": "HP-31E", "family": "Spice"},
    "32e": {"title": "HP-32E", "family": "Spice"},
    "33c": {"title": "HP-33C", "family": "Spice", "programs": True, "continuous": True},
    "33e": {"title": "HP-33E", "family": "Spice", "programs": True, "continuous": False},
    "37e": {"title": "HP-37E", "family": "Spice"},
    "38c": {"title": "HP-38C", "family": "Spice", "programs": True, "continuous": True},
    "38e": {"title": "HP-38E", "family": "Spice", "programs": True, "continuous": False},
    "45": {"title": "HP-45", "family": "Classic"},
    "55": {"title": "HP-55", "family": "Classic", "programs": True, "continuous": False},
    "70": {"title": "HP-70", "family": "Classic"},
    "80": {"title": "HP-80 (patent version)", "family": "Classic"},
    "75c": {"title": "HP-75C", "family": "Portable computers", "hp75": True},
    "41c": {"title": "HP-41C", "family": "HP-41", "programs": True, "modules": True,
            "continuous": True},
    "41cv": {"title": "HP-41CV", "family": "HP-41", "programs": True, "modules": True,
             "continuous": True},
    "65": {"title": "HP-65", "family": "Magnetic cards", "programs": True, "continuous": False,
           "card": {"switch": 1, "write": 1, "extension": "prog"}},
    "67": {"title": "HP-67", "family": "Magnetic cards", "programs": True, "continuous": False,
           "card": {"switch": 1, "write": 0, "extension": "xml"}},
    "19c": {"title": "HP-19C", "family": "Printers", "programs": True, "printer": True, "continuous": True},
    "91": {"title": "HP-91", "family": "Printers", "printer": True},
    "92": {"title": "HP-92", "family": "Printers", "printer": True},
    "95c": {"title": "HP-95C", "family": "Printers", "programs": True, "printer": True,
            "programSlots": True},
}


def engine_for(model):
    spec = MODELS[model]
    if spec.get("hp75"):
        return "np_lite_hp75_wasm"
    if spec.get("card"):
        return "np_lite_cards_wasm"
    if spec.get("modules"):
        return "np_lite_hp41_wasm"
    if spec["family"] == "Voyager":
        return "np_lite_voyager_wasm"
    if spec.get("watch"):
        return "np_lite_watch_wasm"
    if spec.get("printer"):
        return "np_lite_wasm"
    return "np_lite_keyboard_wasm" if spec.get("programs") else "np_lite_simple_wasm"


def face_pages(ce_variants):
    """The pages for a second face of a calculator. ce_variants: tools/voyager_ce.py VARIANTS."""
    pages = {model + "ce": MODELS[model] | {"title": title, "base": model, "firmware": firmware, "variant": "ce"}
             for model, (title, firmware) in ce_variants.items()}
    # A page is one face: the HP-41CX's DM Style, on the same firmware, has its own.
    pages["41cxdm"] = MODELS["41cx"] | {"title": "HP-41CX DM Style", "base": "41cx", "variant": "dmstyle"}
    # The same HP-80 face, with a second firmware and its own saved session.
    pages["80regular"] = MODELS["80"] | {"title": "HP-80 (Teenix's regular version)", "base": "80", "firmware": "80-regular"}
    return pages
