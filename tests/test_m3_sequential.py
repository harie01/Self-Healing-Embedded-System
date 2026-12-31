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

    def test_every_scheduled_fault_is_applied_while_recovery_remains_available(self):
        # AegisMem must complete all four scheduled events. The dual-bank
        # comparison is intentionally tested separately: it must fail closed
        # once both copies are exhausted and therefore cannot apply later events.
        for row in self.run_k(MODE_AEGIS, 4):
            self.assertEqual(row["faults_applied"], 4, row)

    def test_dual_bank_survives_one_fault_but_not_two(self):
        for row in self.run_k(MODE_DUAL, 1):
            self.assertEqual(row["successful_recovery"], 1, row)
        for row in self.run_k(MODE_DUAL, 2):
            self.assertEqual(row["telemetry_lost"], 1, row)
            self.assertEqual(row["silent_corruption"], 0, row)

    def test_aegismem_survives_nine_correctable_events_with_thresholded_relocation(self):
        # AegisMem deliberately accumulates three corrected single-bit events
        # before quarantining a block. This avoids consuming one spare per
        # transient upset. Nine events therefore cause three verified moves,
        # not nine; the previous oracle contradicted the implemented policy.
        for row in self.run_k(MODE_AEGIS, 9):
            self.assertEqual(row["successful_recovery"], 1, row)
            self.assertEqual(row["relocations_succeeded"], 3, row)
            self.assertEqual(row["silent_corruption"], 0, row)

    def test_aegismem_spare_exhaustion_is_explicitly_fail_closed(self):
        # Each three corrected events consume one verified replacement block.
        # The 16-block map starts with four active + four backup blocks and one
        # immutable Golden Core; low-priority shedding can reclaim both blocks
        # of two tasks. Eleven replacements are therefore available. The 12th
        # relocation request must stop service explicitly rather than borrow
        # Golden Core or claim recovery with an unverified mapping.
        for row in self.run_k(MODE_AEGIS, 36):
            self.assertEqual(row["faults_applied"], 36, row)
            self.assertEqual(row["silent_corruption"], 0, row)
            self.assertEqual(row["telemetry_alive"], 1, row)
            self.assertEqual(row["final_verified"], 0, row)
            self.assertEqual(row["final_sys_state"], 7, row)  # SYS_FAIL_CLOSED
            self.assertEqual(row["explicit_fail_closed"], 1, row)


if __name__ == "__main__":
    unittest.main()