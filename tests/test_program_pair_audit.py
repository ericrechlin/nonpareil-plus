#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Small fixtures for the opt-in program pair audit."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from program_pair_audit import (  # noqa: E402
    Driver, Keyboard, Program, adapt_script, compare, compare_checkpoint, replay_context,
)
from program_pair_branches import Instructions, assess  # noqa: E402

DRIVER = None


class PairAudit(unittest.TestCase):
    def test_merged_instructions(self):
        if not DRIVER:
            self.skipTest("pass the np-program-pair-audit executable to test C measurements")
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            source = directory / "merged.txt"
            source.write_text("model: 55\n01 31\n02 12\n03 84\n", encoding="utf-8")
            with (directory / "stderr").open("w") as log:
                driver = Driver(DRIVER, directory, log)
                try:
                    rows = driver.call(("measure", "55", str(source), "", "-"))
                finally:
                    driver.close()
            row = next(item for item in rows if item[:2] == ["pair", "97"])
            self.assertEqual(row[2], "translated")
            self.assertEqual(row[4:7], ["3", "2", "2"])
            self.assertEqual(row[12], "2")

    def test_last_printed_digit(self):
        self.assertEqual(compare("1.24", "1.2500", "1.24", False), "match")
        self.assertEqual(compare("1.24", "1.26", "1.24", False), "different")
        self.assertEqual(compare("1.37", "1.24", "1.24", False), "source oracle")

    def test_card_display_oracle(self):
        self.assertEqual(compare("15.52 03", "15520.00", "15.5203", False), "match")
        self.assertEqual(compare("15.52 03", "15.52", "15.5203", False), "different")
        self.assertEqual(compare("Error .", "Error", "Error", False), "match")

    def test_pair_precision_keeps_wrong_results_visible(self):
        source = "7.417614092-67"
        def check(target_model, target_display):
            return compare_checkpoint("10 Incomplete Gamma Function.txt", "67", target_model,
                                      3, source, target_display, source, False)

        self.assertEqual(check("15c", "7.417614-67"), ("match", "scientific display precision"))
        for model, display in (("12c", "7.417614-67"), ("15c", "7.417614-66"),
                               ("15c", "-7.417614-67"), ("15c", "Error 0"),
                               ("15c", "7.417615-67")):
            with self.subTest(model=model, display=display):
                self.assertEqual(check(model, display), ("different", ""))

    def test_probed_precision_formats(self):
        for name, model, checkpoint, source, target, status, reason in (
            ("Surv1-15A.prog", "41cx", 2, "48.0000", "47.5960", "match", "whole-second H.MS"),
            ("Surv1-15A.prog", "41cx", 3, "48.0000", "47.5960", "different", ""),
            ("EE1-01A.prog", "41-bundled", 5, "1.258205", "1,258,230.303", "different", ""),
            ("EE1-01A.prog", "41-reader", 5, "1.258205", "1.2582 05", "match", "identical displayed digits with a separate exponent field"),
        ):
            with self.subTest(name=name, model=model, checkpoint=checkpoint):
                self.assertEqual(compare_checkpoint(name, "65", model, checkpoint, source, target,
                                                    source, False), (status, reason))

    def test_branch_only_estimate_keeps_other_requirements(self):
        source = Instructions([["step", "1", "LBLA"], ["step", "2", "RCL0"],
                               ["step", "3", "GTOA"]])
        self.assertEqual(assess(source, {"RCL0": 1, "GTO@1": 1}, 49),
                         "branch-only encoding fits")
        self.assertEqual(assess(source, {"GTO@1": 1}, 49), "other instruction RCL0")

    def test_hp41_helper_label_keeps_implicit_classic_entry(self):
        class Catalog:
            def call(self, request):
                if request[-1].startswith("41"):
                    return [["step", "1", 'LBL "AUDITAA"'], ["step", "2", "LBL 10"],
                            ["step", "3", "LBL 11"]]
                return [["step", "1", "STO1"], ["step", "2", "LBLB"]]

        program = Program("implicit A", "65", Path("unused"))
        entries, *_ = replay_context(Catalog(), program, "41cx")
        self.assertEqual(entries, {"A", "C", "D", "E"})
        entries, *_ = replay_context(Catalog(), program, "41-bundled")
        self.assertEqual(entries, {"C", "D", "E"})

    def test_unmapped_suffix_retains_first_checkpoint(self):
        class Catalog:
            def call(self, request):
                code = "84" if request[1] == "67" else "51"
                return [["key", code, "R/S", "", "0"], ["cmd", "R/S", code]]

        keyboards = {model: Keyboard(Catalog(), model) for model in ("67", "97")}
        script, checks, reason = adapt_script("keys: R/S => 4\nswitch: 1 1", "67", "97", keyboards)
        self.assertEqual(script, "keys: #51\nwait: 30\nkeys:  => 4\n")
        self.assertEqual(checks, [(3, "keys: R/S", "4")])
        self.assertIn("model-specific", reason)

    def test_repeated_letter_entries_follow_the_source_fetch(self):
        class Catalog:
            def call(self, request):
                if request[1] == "65":
                    return [["key", "11", "A", "A", "0"], ["key", "72", "1", "", "0"],
                            ["cmd", "1", "1"]]
                return [["key", "13", "GTO", "", "0"], ["key", "84", "R/S", "", "0"],
                        ["key", "82", "0", "", "0"], ["key", "72", "1", "", "0"],
                        ["key", "73", "2", "", "0"], ["cmd", "1", "1"],
                        ["cmd", "GTO@2", "13 02"], ["cmd", "GTO@11", "13 11"],
                        ["cmd", "R/S", "84"]]

        keyboard = {model: Keyboard(Catalog(), model) for model in ("65", "25")}
        entries = {"label:A": ((1, 3, "2"), (10, 12, "11"))}
        text = "keys: 1 A\nwait: 1\nkeys: A => 2"
        script, _, reason = adapt_script(text, "65", "25", keyboard, step_entries=entries,
                                         source_entries={2: 3, 3: 12})
        self.assertEqual(script, "keys: #72 #13 #82 #73 #84\nwait: 1\nkeys: #13 #72 #72 #84 => 2\n")
        self.assertEqual(reason, "")

    def test_absolute_branch_keeps_both_address_digits(self):
        class Catalog:
            def call(self, request):
                return [["key", "13", "GTO", "", "0"], ["key", "72", "0", "", "0"],
                        ["key", "74", "3", "", "0"], ["cmd", "GTO@0", "13 00"],
                        ["cmd", "GTO@3", "13 03"]]

        keyboard = Keyboard(Catalog(), "25")
        self.assertEqual(keyboard.decode("GTO 0 3"), ["GTO@3"])

    def test_long_keyboard_setup_keeps_every_key_and_checkpoint(self):
        class Catalog:
            def call(self, request):
                code = "72" if request[1] == "25" else "47"
                return [["key", code, "0", "", "0"], ["cmd", "0", "0"]]

        keyboards = {model: Keyboard(Catalog(), model) for model in ("25", "29c")}
        text = "keys: " + "0 " * 80 + "=> 0"
        script, checks, reason = adapt_script(text, "25", "29c", keyboards)
        lines = script.splitlines()
        self.assertTrue(all(len(line[6:].split("=>")[0].rstrip()) <= 255 for line in lines))
        self.assertEqual(script.count("#47"), 80)
        self.assertEqual(checks, [(len(lines), text.split("=>")[0].rstrip(), "0")])
        self.assertEqual(reason, "")

    def test_embedded_topcat_call_waits_for_voyager(self):
        class Catalog:
            def call(self, request):
                if request[1] == "67":
                    return [["key", "11", "A", "A", "0"], ["key", "72", "1", "", "0"],
                            ["cmd", "1", "1"]]
                return [["key", "11", "", "A", "0"], ["key", "32", "GSB", "", "0"],
                        ["key", "37", "1", "", "0"], ["cmd", "GSBA", "32 11"],
                        ["key", "22", "GTO", "", "0"], ["key", "48", ".", "", "0"],
                        ["key", "47", "0", "", "0"], ["cmd", "1", "1"]]

        keyboards = {model: Keyboard(Catalog(), model) for model in ("67", "11c")}
        for text in ("keys: A 1 => 1", "keys: A\nkeys: 1 => 1", "keys: A\nwait: 3\nkeys: 1 => 1"):
            script, _, _ = adapt_script(text, "67", "11c", keyboards)
            self.assertEqual(script, "keys: #32 #11\nwait: 15\nkeys: #37 => 1\n")


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop()).resolve() if len(sys.argv) == 2 else None
    unittest.main()
