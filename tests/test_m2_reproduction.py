"""Fast regression: the first two trials of every scenario match the archived M2 rows exactly.

Full reproduction (1,800 and 900 trials) is performed by experiments/verify_m2_reproduction.py.
"""
import csv
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / "results" / "m2" / "raw_trials.csv"
LIB = ROOT / "results" / "m2" / "archive" / "libaegismem_archived_095d82b8.dll"


class M2ReproductionSubsetTest(unittest.TestCase):
    @unittest.skipUnless(ARCHIVE.exists() and LIB.exists(),
                         "archived dataset or C library missing (run experiments/build_library.py)")
    def test_first_two_trials_match_archive_exactly(self):
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run(
                [sys.executable, str(ROOT / "experiments" / "run_m2_comparative.py"),
                 "--trials", "2", "--seed", "20261229", "--out", tmp],
                check=True, stdout=subprocess.DEVNULL,
                env=dict(os.environ, AEGIS_LIB=str(LIB)),
            )
            regenerated = list(csv.DictReader(open(Path(tmp) / "raw_trials.csv", newline="", encoding="utf-8")))
        archived = {
            (r["scenario"], r["mode_id"], r["seed"]): r
            for r in csv.DictReader(open(ARCHIVE, newline="", encoding="utf-8"))
        }
        self.assertEqual(len(regenerated), 6 * 2 * 3)
        for row in regenerated:
            key = (row["scenario"], row["mode_id"], row["seed"])
            self.assertIn(key, archived)
            for field, value in row.items():
                self.assertEqual(value, archived[key][field], f"{key} field {field}")
        # The deliberately unrecoverable scenario must fail closed on the aegismem architecture.
        for row in regenerated:
            if row["scenario"] == "active_and_backup_corrupt" and row["architecture"] == "aegismem":
                self.assertEqual(row["tick_rc"], "-3")
                self.assertEqual(row["fail_closed"], "1")
                self.assertEqual(row["silent_corruption"], "0")


if __name__ == "__main__":
    unittest.main()