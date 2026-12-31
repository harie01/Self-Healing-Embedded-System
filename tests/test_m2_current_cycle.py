import unittest

from experiments import run_m2_comparative as m2
from experiments.run_m2_comparative import (
    AEGIS_ERR_RECOVERY_PENDING,
    AEGIS_SYS_FAIL_CLOSED,
    AEGIS_SYS_NORMAL,
    AEGIS_TASK_FAILED_CLOSED,
    classify_current_outcome,
    tick_until_quiescent,
)


class FakeEngine:
    def __init__(self, results):
        self.results = list(results)
        self.calls = 0

    def aegis_ffi_tick(self):
        self.calls += 1
        return self.results.pop(0) if self.results else AEGIS_ERR_RECOVERY_PENDING


class M2CompleteHealthCycleTests(unittest.TestCase):
    def test_pending_ticks_continue_until_transaction_is_complete(self):
        engine = FakeEngine([AEGIS_ERR_RECOVERY_PENDING, AEGIS_ERR_RECOVERY_PENDING, 0])
        self.assertEqual(tick_until_quiescent(engine, max_cycles=8), (0, 3, False))
        self.assertEqual(engine.calls, 3)

    def test_persistent_fault_observations_continue_before_quiescence(self):
        engine = FakeEngine([0, 0, AEGIS_ERR_RECOVERY_PENDING, 0])
        self.assertEqual(tick_until_quiescent(engine, max_cycles=8, min_cycles=3), (0, 4, False))
        self.assertEqual(engine.calls, 4)

    def test_minimum_observation_count_must_fit_bound(self):
        engine = FakeEngine([0])
        with self.assertRaises(ValueError):
            tick_until_quiescent(engine, max_cycles=2, min_cycles=3)

    def test_pending_cycle_limit_is_explicitly_incomplete(self):
        engine = FakeEngine([AEGIS_ERR_RECOVERY_PENDING] * 4)
        self.assertEqual(tick_until_quiescent(engine, max_cycles=4), (AEGIS_ERR_RECOVERY_PENDING, 4, True))

    def test_explicit_fail_closed_can_keep_diagnostics_alive(self):
        outcome = classify_current_outcome(AEGIS_SYS_FAIL_CLOSED, {"0": AEGIS_TASK_FAILED_CLOSED}, True, False)
        self.assertTrue(outcome["fail_closed"])
        self.assertFalse(outcome["hard_crash"])
        self.assertFalse(outcome["silent_corruption"])
        self.assertFalse(outcome["successful_recovery"])

    def test_serving_bad_data_is_silent_corruption(self):
        outcome = classify_current_outcome(AEGIS_SYS_NORMAL, {"0": 0}, True, False)
        self.assertTrue(outcome["silent_corruption"])
        self.assertFalse(outcome["fail_closed"])

    def test_verified_data_is_success(self):
        outcome = classify_current_outcome(AEGIS_SYS_NORMAL, {"0": 0}, True, True)
        self.assertTrue(outcome["successful_recovery"])
        self.assertFalse(outcome["silent_corruption"])

    def test_pending_bound_exhaustion_blocks_success_classification(self):
        outcome = classify_current_outcome(AEGIS_SYS_NORMAL, {"0": 0}, True, True, True)
        self.assertFalse(outcome["successful_recovery"])


@unittest.skipUnless(m2.LIB.exists(), "compiled C engine missing (build before integration tests)")
class M2EngineOracleIntegrationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lib = m2.bind()

    def test_correctable_single_bit_is_verified_as_application_data(self):
        row = m2.trial(self.lib, "single_bit_transient", 2, 2026123101, complete_health_cycle=True)
        self.assertEqual(row["all_target_data_valid"], 1, row)
        self.assertEqual(row["silent_corruption"], 0, row)
        self.assertEqual(row["successful_recovery"], 1, row)

    def test_bad_first_spare_is_rejected_before_verified_replacement(self):
        row = m2.trial(self.lib, "bad_first_spare", 2, 2026123102, complete_health_cycle=True)
        self.assertEqual(row["bad_spares_rejected"], 1, row)
        self.assertEqual(row["relocations_succeeded"], 1, row)
        self.assertEqual(row["all_target_data_valid"], 1, row)
        self.assertEqual(row["silent_corruption"], 0, row)
        self.assertEqual(row["successful_recovery"], 1, row)

    def test_two_critical_faults_are_relocated_independently(self):
        row = m2.trial(self.lib, "two_critical_blocks", 2, 2026123103, complete_health_cycle=True)
        self.assertEqual(row["relocations_succeeded"], 2, row)
        self.assertEqual(row["all_target_data_valid"], 1, row)
        self.assertEqual(row["silent_corruption"], 0, row)


if __name__ == "__main__":
    unittest.main()
