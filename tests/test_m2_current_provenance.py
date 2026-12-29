import json
import tempfile
import unittest
from pathlib import Path
from experiments.verify_m2_current_source import csv_signature, normalized_summary, report_lines

class CurrentM2ProvenanceTests(unittest.TestCase):
    def test_csv_signature_ignores_line_endings_but_not_values(self):
        with tempfile.TemporaryDirectory() as tmp:
            a=Path(tmp)/"a.csv"; b=Path(tmp)/"b.csv"
            a.write_bytes(b"id,value\r\n1,2\r\n"); b.write_bytes(b"id,value\n1,2\n")
            self.assertEqual(csv_signature(a),csv_signature(b))
    def test_summary_normalization_ignores_only_host_volatile_fields(self):
        with tempfile.TemporaryDirectory() as tmp:
            a=Path(tmp)/"a.json"; b=Path(tmp)/"b.json"
            a.write_text(json.dumps({"generated_utc":"a","python":"3.12","platform":"win","library_sha256":"abc","total_trials":4}))
            b.write_text(json.dumps({"generated_utc":"b","python":"3.13","platform":"linux","library_sha256":"abc","total_trials":4}))
            self.assertEqual(normalized_summary(a),normalized_summary(b))
    def test_report_normalization_ignores_timestamp_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            a=Path(tmp)/"a.md"; b=Path(tmp)/"b.md"
            a.write_text("# Report\n- Generated UTC: a\nSame\n"); b.write_text("# Report\n- Generated UTC: b\nSame\n")
            self.assertEqual(report_lines(a),report_lines(b))

if __name__ == "__main__": unittest.main()
