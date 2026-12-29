import unittest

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


if __name__ == "__main__":
    unittest.main()
