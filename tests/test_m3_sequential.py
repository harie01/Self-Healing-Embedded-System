"""Regression tests for the M3 repeated-permanent-fault scenario (behavioural, not cosmetic).

These pin the observed engine behaviour so that a change to spare handling, shedding or
golden fallback is caught. The full 100-trial sweep is reproduced by
experiments/run_m3_sequential.py.
"""
import importlib.util
import os
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / "c_core" / ("libaegismem.dll" if os.name == "nt" else "libaegismem.so")
HARNESS = ROOT / "experiments" / "run_m3_sequential.py"
MODE_DUAL, MODE_AEGIS = 1, 2


def load():
    spec = importlib.util.spec_from_file_location("m3_seq", HARNESS)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


@unittest.skipUnless(LIB.exists(), "C library missing (run experiments/build_library.py)")
class M3RepeatedFaultTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.m3 = load()
        cls.lib = cls.m3.M2.bind()

    def run_k(self, mode, k, seeds=range(3)):
        return [self.m3.trial(self.lib, mode, 20270101 + k * 100000 + ti, k) for ti in seeds]

    def test_every_injected_fault_is_applied(self):
        for mode in (MODE_DUAL, MODE_AEGIS):
            for row in self.run_k(mode, 4):
                self.assertEqual(row["faults_applied"], 4, row)

    def test_dual_bank_survives_one_fault_but_not_two(self):
        for row in self.run_k(MODE_DUAL, 1):
            self.assertEqual(row["successful_recovery"], 1, row)
        for row in self.run_k(MODE_DUAL, 2):
            self.assertEqual(row["fail_closed"], 1, row)
            self.assertEqual(row["silent_corruption"], 0, row)

    def test_aegismem_survives_nine_consecutive_faults_with_one_relocation_each(self):
        for row in self.run_k(MODE_AEGIS, 9):
            self.assertEqual(row["successful_recovery"], 1, row)
            self.assertEqual(row["relocations_succeeded"], 9, row)
            self.assertEqual(row["silent_corruption"], 0, row)

    def test_aegismem_exhaustion_is_flagged_never_silent(self):
        for row in self.run_k(MODE_AEGIS, 12):
            self.assertEqual(row["silent_corruption"], 0, row)
            if row["telemetry_alive"] == 1:
                self.assertEqual(row["final_sys_state"], 7, row)  # SYS_FAIL_CLOSED: explicit, not Golden Core


if __name__ == "__main__":
    unittest.main()