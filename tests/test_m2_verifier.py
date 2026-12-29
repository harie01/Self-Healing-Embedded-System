import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

from experiments.verify_m2_reproduction import compare


class M2VerifierCsvComparisonTests(unittest.TestCase):
    def _bundle(self, root: Path, csv_bytes: bytes) -> Path:
        root.mkdir(parents=True, exist_ok=True)
        (root / "raw_trials.csv").write_bytes(csv_bytes)
        (root / "summary.json").write_text(json.dumps({"total_trials": 1}), encoding="utf-8")
        (root / "REPORT.md").write_text(
            "# Report\n- Generated UTC: volatile\n- Engine source SHA-256: volatile\n\nSame report.\n",
            encoding="utf-8",
        )
        return root

    def test_different_csv_bytes_with_identical_rows_are_semantic_match(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            archive = self._bundle(base / "archive", b"id,value\r\n1,2\r\n")
            regenerated = self._bundle(base / "regenerated", b'id,value\n"1","2"\n')
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                self.assertEqual(compare(archive, regenerated), [])
            self.assertIn("parsed rows and columns match", output.getvalue())

    def test_different_csv_values_are_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            archive = self._bundle(base / "archive", b"id,value\n1,2\n")
            regenerated = self._bundle(base / "regenerated", b"id,value\n1,3\n")
            self.assertIn(
                "raw_trials.csv parsed schema or row values differ",
                compare(archive, regenerated),
            )


if __name__ == "__main__":
    unittest.main()
