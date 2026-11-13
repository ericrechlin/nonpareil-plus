"""Parser/checker unit tests only: synthetic records are not V41 runtime evidence."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import v41_live_examples as reference


class SnapshotChecks(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.lod = Path(self.directory.name) / "state.lod"
        self.text = self.lod.with_suffix(".txt")

    def test_v41_byte_order_and_case(self):
        self.lod.write_text(":RAM 003 01 14 59 00 00 00 04 ; X\n:ram 005 4E 20 48 45 50 41 58\n")
        self.assertEqual(reference.read_lod(self.lod), {3: "01145900000004", 5: "4e204845504158"})

    def test_reject_bad_records(self):
        for body in ("", ":RAM 003 01", ":RAM 400 00 00 00 00 00 00 00", ":RAM 003 100 00 00 00 00 00 00", ":RAM 003 00 00 00 00 00 00 GG", ":RAM 003 00 00 00 00 00 00 00\n" * 2):
            with self.subTest(body=body):
                self.lod.write_text(body)
                with self.assertRaises(ValueError):
                    reference.read_lod(self.lod)

    def test_missing_wrong_and_matching_ram(self):
        self.lod.write_text(":RAM 003 01 14 59 00 00 00 04\n")
        for ram, errors in (({"003": "01145900000004"}, False), ({"003": "00000000000000"}, True), ({"005": "00000000000000"}, True)):
            self.assertEqual(bool(reference.compare(dict(ram=ram), self.lod)), errors)

    def test_clipboard_is_required_and_distinguishes_o_zero(self):
        self.lod.write_text(":RAM 003 01 60 00 00 00 00 01\n")
        item = dict(ram={"003": "01600000000001"}, display="20 O")
        self.assertTrue(reference.compare(item, self.lod, self.text))
        self.text.write_text("        20 0\n")
        self.assertTrue(reference.compare(item, self.lod, self.text))
        self.text.write_text("        20 O\r\n")
        self.assertEqual(reference.compare(item, self.lod, self.text), [])

    def test_empty_manifest_cannot_pass(self):
        path = self.lod.with_suffix(".json")
        path.write_text('{"cases":[]}')
        with self.assertRaises(ValueError):
            reference.check(path)

    def test_reference_catalog_capture_required(self):
        self.lod.write_text(":RAM 003 00 00 00 00 00 00 00\n")
        item = dict(ram={}, catalog_empty=True)
        path = self.lod.with_suffix(".catalog.json")
        self.assertTrue(reference.compare(item, self.lod, catalog=path))
        for value in ('{}', '{"items":["TST"]}', '{"items":null}'):
            path.write_text(value)
            self.assertTrue(reference.compare(item, self.lod, catalog=path))
        path.write_text('{"items":[]}')
        self.assertEqual(reference.compare(item, self.lod, catalog=path), [])


if __name__ == "__main__":
    unittest.main()
