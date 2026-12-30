"""Test scripts/build_phrase_table.py with a small in-memory row set.

Use: python scripts/test_build_phrase_table.py
"""
import sys
import unittest
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_phrase_table as phrase


class BuildPhraseTableTest(unittest.TestCase):
    def test_deterministic_utf16_and_first_last_rows(self):
        rows = [("甲乙", 2), ("乙甲", 1), ("甲丙", 3), ("甲丁", 3)]
        first, _ = phrase.render(rows, database_sha256="abc")
        second, _ = phrase.render(iter(rows), database_sha256="abc")
        self.assertEqual(first, second)
        self.assertTrue(first.startswith(b"\xff\xfe"))
        text = first.decode("utf-16")
        entries = [line for line in text.splitlines() if line and not line.startswith("#") and not line.startswith("%")]
        self.assertEqual(["\u4e59\t\u7532", "\u7532\t\u4e01", "\u7532\t\u4e19", "\u7532\t\u4e59"], entries)

    def test_technical_filters_and_score_limit(self):
        rows = [("甲乙", 10), ("乙丙", 2), ("一", 99), ("#甲", 99),
                ("%甲", 99), ("甲\t乙", 99), ("甲\n乙", 99), ("甲丁", 1)]
        data, counts = phrase.render(rows, min_basescore=2, database_sha256="abc")
        self.assertIn("甲\t乙".encode("utf-16-le"), data)
        self.assertNotIn("甲\t丁".encode("utf-16-le"), data)
        self.assertEqual(1, counts["one-character word"])
        self.assertEqual(2, counts["unsupported first character"])
        self.assertEqual(2, counts["word cannot be held in a CIN row"])
        self.assertEqual(1, counts["below score limit"])
        self.assertEqual(2, counts["included"])


if __name__ == "__main__":
    unittest.main()
