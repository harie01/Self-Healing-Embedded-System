"""Historical subset regression; only enabled when both historical artifacts are restored."""
import csv
import hashlib
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / "results" / "m2" / "raw_trials.csv"
LIB = ROOT / "results" / "m2" / "archive" / "libaegismem_archived_095d82b8.dll"
EXPECTED_LIBRARY_SHA256 = "095d82b8dff07a765e51c0e8a1b2e83ca01c8bec1c9e4b51a93e694a32cf5cc6"
EXPECTED_CSV_PREFIX = "b188d352"
EXPECTED_CSV_SUFFIX = "802c"

def historical_artifacts_restored():
    if not ARCHIVE.is_file() or not LIB.is_file():
        return False
    library_hash = hashlib.sha256(LIB.read_bytes()).hexdigest()
    csv_hash = hashlib.sha256(ARCHIVE.read_bytes()).hexdigest()
    return library_hash == EXPECTED_LIBRARY_SHA256 and csv_hash.startswith(EXPECTED_CSV_PREFIX) and csv_hash.endswith(EXPECTED_CSV_SUFFIX)


class M2ReproductionSubsetTest(unittest.TestCase):
    @unittest.skipUnless(historical_artifacts_restored(),
                         "historical M2 DLL/CSV pair is not restored; current tracked CSV is a replacement artifact")
    def test_first_two_trials_match_historical_archive_rows(self):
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