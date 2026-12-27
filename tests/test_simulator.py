"""
Unit tests for the EC-02 self-healing memory simulator.

Run from the repository root:
    python -m unittest discover -s tests -v

Only the Python standard library is used.
"""

import contextlib
import io
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "simulator"))

import self_healing_sim as sim  # noqa: E402
from self_healing_sim import (  # noqa: E402
    FaultKind, Memory, Mode, Priority, SelfHealingEngine, StandardWatchdogSystem,
    Status, crc32, golden_image, image_crc_ok, seal, task_image,
)


def quiet_engine():
    return SelfHealingEngine(verbose=False)


def entry(engine, name):
    return next(e for e in engine.table if e.name == name)


class TestCrcAndMemoryModel(unittest.TestCase):
    def test_crc32_matches_known_value(self):
        # Standard CRC-32 check value for the ASCII string "123456789"
        self.assertEqual(crc32(b"123456789"), 0xCBF43926)

    def test_seal_and_verify(self):
        img = seal(b"hello")
        self.assertEqual(len(img), sim.BLOCK_SIZE)
        self.assertTrue(image_crc_ok(img))
        broken = bytearray(img)
        broken[0] ^= 0x01
        self.assertFalse(image_crc_ok(bytes(broken)))

    def test_stuck_at_bits_ignore_writes(self):
        mem = Memory()
        mem.write_block(4, b"\xFF" * sim.BLOCK_SIZE)
        mem.inject_stuck_at(4, 0)
        self.assertFalse(mem.write_block(4, b"\xAA" * sim.BLOCK_SIZE))
        self.assertEqual(mem.read_block(4), b"\x00" * sim.BLOCK_SIZE)

        mem.inject_stuck_at(5, 1)
        self.assertFalse(mem.write_block(5, b"\x00" * sim.BLOCK_SIZE))
        self.assertEqual(mem.read_block(5), b"\xFF" * sim.BLOCK_SIZE)

    def test_partial_stuck_at_fault_is_caught_by_pattern_test(self):
        mem = Memory()
        mem.inject_stuck_at(6, 1, start=20, length=1)  # only one byte frozen
        self.assertFalse(mem.pattern_test(6))
        self.assertTrue(mem.pattern_test(7))

    def test_soft_error_changes_data_but_cells_stay_writable(self):
        mem = Memory()
        img = task_image("CONTROL")
        mem.write_block(5, img)
        mem.inject_soft_error(5, offset=12, bit=3)
        self.assertFalse(image_crc_ok(mem.read_block(5)))
        self.assertTrue(mem.pattern_test(5))
        self.assertTrue(mem.write_block(5, img))


class TestNormalBoot(unittest.TestCase):
    def test_normal_boot_is_clean(self):
        eng = quiet_engine()
        eng.boot()
        self.assertEqual(eng.mode_name(), "NORMAL")
        self.assertEqual(eng.dead_blocks(), [])
        for e in eng.table:
            self.assertEqual(e.mode, Mode.NORMAL)
            self.assertTrue(image_crc_ok(eng.mem.read_block(e.active_block)))
            self.assertTrue(image_crc_ok(eng.mem.read_block(e.backup_block)))
        self.assertTrue(image_crc_ok(eng.mem.read_block(eng.golden_block)))
        for _ in range(5):
            self.assertTrue(eng.tick())
        self.assertEqual(eng.uptime_pct(), 100.0)
        self.assertEqual(eng.recoveries, [])

    def test_memory_layout_has_16_blocks_and_reserved_areas(self):
        eng = quiet_engine()
        self.assertEqual(len(eng.blocks), 16)
        roles = [b.role for b in eng.blocks]
        self.assertEqual(roles.count(sim.ROLE_FAULT_MAP), 3)
        self.assertEqual(roles.count(sim.ROLE_GOLDEN), 1)
        self.assertEqual(roles.count(sim.ROLE_SPARE), 4)
        priorities = {e.name: e.priority for e in eng.table}
        self.assertEqual(priorities["TELEMETRY"], Priority.CRITICAL)
        self.assertEqual(priorities["SCIENCE_LOG"], Priority.OPTIONAL)


class TestDetectionAndDiagnosis(unittest.TestCase):
    def test_crc_mismatch_is_detected(self):
        eng = quiet_engine()
        eng.boot()
        eng.mem.inject_stuck_at(4, 0)
        self.assertFalse(image_crc_ok(eng.mem.read_block(4)))
        records = eng.scrub()
        self.assertTrue(any(r["block"] == 4 for r in records))
        self.assertTrue(any(ev.step == "DETECT" and "block 4" in ev.message
                            for ev in eng.log.events))

    def test_soft_error_is_repaired_in_place_not_blacklisted(self):
        eng = quiet_engine()
        eng.boot()
        eng.mem.inject_soft_error(5, offset=12, bit=3)
        records = eng.scrub()
        self.assertEqual(records[0]["action"], "soft-repair")
        self.assertEqual(entry(eng, "CONTROL").active_block, 5)
        self.assertNotEqual(eng.fmap.block_status[5], Status.DEAD)
        self.assertTrue(image_crc_ok(eng.mem.read_block(5)))

    def test_permanent_fault_is_blacklisted_and_relocated(self):
        eng = quiet_engine()
        eng.boot()
        eng.mem.inject_stuck_at(5, 1)
        records = eng.scrub()
        self.assertEqual(records[0]["action"], "relocated")
        self.assertEqual(eng.fmap.block_status[5], Status.DEAD)
        ctrl = entry(eng, "CONTROL")
        self.assertNotEqual(ctrl.active_block, 5)
        self.assertEqual(ctrl.mode, Mode.RELOCATED)
        self.assertTrue(image_crc_ok(eng.mem.read_block(ctrl.active_block)))

    def test_diagnose_distinguishes_soft_from_permanent(self):
        eng = quiet_engine()
        eng.mem.inject_soft_error(12)
        self.assertEqual(eng.diagnose(12), FaultKind.SOFT)
        eng.mem.inject_stuck_at(13, 0)
        self.assertEqual(eng.diagnose(13), FaultKind.PERMANENT)

    def test_repeated_soft_errors_mark_block_suspect(self):
        eng = quiet_engine()
        eng.boot()
        for _ in range(sim.SOFT_RETRY_LIMIT):
            eng.mem.inject_soft_error(6, offset=30)
            eng.scrub()
        self.assertEqual(eng.fmap.block_status[6], Status.SUSPECT)
        self.assertEqual(entry(eng, "SCIENCE_LOG").active_block, 6)


class TestFaultMapRedundancy(unittest.TestCase):
    def test_one_corrupt_copy_is_outvoted_and_repaired_if_soft(self):
        eng = quiet_engine()
        eng.boot()
        eng.fmap.block_status[8] = Status.DEAD  # a known truth stored in the map
        eng.save_fault_map()
        eng.mem.inject_soft_error(0, offset=5)  # corrupt copy 0, cells still fine
        eng.fmap.block_status[8] = Status.HEALTHY  # forget it in RAM; must reload
        bad = eng.load_fault_map()
        self.assertEqual(bad, 1)
        self.assertEqual(eng.fmap.block_status[8], Status.DEAD)
        self.assertEqual(eng.map_repairs, 1)
        self.assertTrue(image_crc_ok(eng.mem.read_block(0)))

    def test_permanently_dead_copy_is_blacklisted_majority_still_works(self):
        eng = quiet_engine()
        eng.boot()
        eng.mem.inject_stuck_at(1, 0)
        eng.load_fault_map()
        self.assertEqual(eng.fmap.block_status[1], Status.DEAD)
        # later changes are still saved and read correctly from the 2 good copies
        eng.mem.inject_stuck_at(4, 0)
        eng.scrub()
        eng.load_fault_map()
        self.assertEqual(eng.fmap.block_status[4], Status.DEAD)
        self.assertEqual(eng.fmap.block_status[1], Status.DEAD)

    def test_two_corrupt_copies_still_leave_one_good_copy(self):
        eng = quiet_engine()
        eng.boot()
        eng.mem.inject_stuck_at(0, 1)
        eng.mem.inject_soft_error(2, offset=9)
        bad = eng.load_fault_map()
        self.assertEqual(bad, 2)
        self.assertEqual(eng.fmap.block_status[0], Status.DEAD)
        self.assertTrue(image_crc_ok(eng.mem.read_block(2)))  # soft copy rewritten

    def test_majority_function(self):
        self.assertEqual(SelfHealingEngine._majority([0, 0, 2]), 0)
        self.assertEqual(SelfHealingEngine._majority([2, 1, 2]), 2)
        self.assertEqual(SelfHealingEngine._majority([0, 2]), 2)  # tie -> cautious


class TestRelocation(unittest.TestCase):
    def test_relocation_moves_task_to_verified_spare_and_keeps_backup(self):
        eng = quiet_engine()
        eng.boot()
        eng.mem.inject_stuck_at(4, 0)
        eng.scrub()
        tele = entry(eng, "TELEMETRY")
        self.assertIn(tele.active_block, sim.SPARE_BLOCKS)
        self.assertEqual(eng.mem.read_block(tele.active_block), task_image("TELEMETRY"))
        self.assertGreaterEqual(tele.backup_block, 0)
        self.assertEqual(eng.mem.read_block(tele.backup_block), task_image("TELEMETRY"))
        self.assertTrue(eng.tick())

    def test_relocation_is_atomic_when_interrupted_before_switch(self):
        eng = quiet_engine()
        eng.boot()
        eng.mem.inject_stuck_at(4, 0)
        eng.interrupt_next_relocation = True
        eng.scrub()
        # power lost before the switch: table must still point to the old block
        self.assertEqual(entry(eng, "TELEMETRY").active_block, 4)
        self.assertNotEqual(entry(eng, "TELEMETRY").mode, Mode.RELOCATED)
        # next scrub retries and completes the move
        eng.scrub()
        tele = entry(eng, "TELEMETRY")
        self.assertNotEqual(tele.active_block, 4)
        self.assertEqual(tele.mode, Mode.RELOCATED)
        self.assertTrue(eng.tick())

    def test_relocation_table_survives_reload_from_fault_map(self):
        eng = quiet_engine()
        eng.boot()
        eng.mem.inject_stuck_at(4, 0)
        eng.scrub()
        moved_to = entry(eng, "TELEMETRY").active_block
        eng.load_fault_map()
        self.assertEqual(entry(eng, "TELEMETRY").active_block, moved_to)

    def test_anti_bricking_when_spare_is_also_bad(self):
        eng = quiet_engine()
        eng.boot()
        eng.mem.inject_stuck_at(12, 0)  # first spare secretly broken
        eng.mem.inject_stuck_at(5, 0)   # CONTROL active block dies
        eng.scrub()
        ctrl = entry(eng, "CONTROL")
        self.assertEqual(eng.fmap.block_status[12], Status.DEAD)
        self.assertNotIn(ctrl.active_block, (5, 12))
        self.assertTrue(image_crc_ok(eng.mem.read_block(ctrl.active_block)))
        self.assertTrue(any("rejected" in ev.message for ev in eng.log.events))

    def test_bad_backup_is_replaced(self):
        eng = quiet_engine()
        eng.boot()
        eng.mem.inject_stuck_at(9, 1)
        eng.scrub()
        ctrl = entry(eng, "CONTROL")
        self.assertEqual(eng.fmap.block_status[9], Status.DEAD)
        self.assertNotEqual(ctrl.backup_block, 9)
        self.assertEqual(eng.mem.read_block(ctrl.backup_block), task_image("CONTROL"))
        self.assertEqual(ctrl.active_block, 5)


class TestDegradation(unittest.TestCase):
    def exhaust_spares(self, eng):
        for b in eng.healthy_spares():
            eng.mem.inject_stuck_at(b, 1)

    def test_optional_task_is_shed_to_save_critical_task(self):
        eng = quiet_engine()
        eng.boot()
        self.exhaust_spares(eng)
        eng.mem.inject_stuck_at(4, 0)
        eng.scrub()
        tele = entry(eng, "TELEMETRY")
        self.assertEqual(tele.mode, Mode.RELOCATED)
        shed = [e.name for e in eng.table if e.mode == Mode.SHED]
        self.assertEqual(len(shed), 1)
        self.assertIn(shed[0], ("SCIENCE_LOG", "DIAGNOSTICS"))
        self.assertFalse(eng.golden_active)
        self.assertTrue(eng.tick())
        self.assertTrue(eng.mode_name().startswith("DEGRADED"))

    def test_optional_tasks_are_shed_before_golden_core(self):
        eng = quiet_engine()
        eng.boot()
        self.exhaust_spares(eng)
        eng.mem.inject_stuck_at(4, 0)
        eng.scrub()
        self.assertFalse(eng.golden_active)
        self.assertTrue(any(e.mode == Mode.SHED for e in eng.table))

    def test_golden_core_fallback_when_telemetry_cannot_be_restored(self):
        eng = quiet_engine()
        eng.boot()
        for b in range(4, sim.NUM_BLOCKS):
            eng.mem.inject_stuck_at(b, 0)
        eng.scrub()
        self.assertTrue(eng.golden_active)
        self.assertEqual(eng.mode_name(), "GOLDEN CORE SAFE MODE")
        self.assertEqual(entry(eng, "TELEMETRY").mode, Mode.LOST)
        for _ in range(3):
            self.assertTrue(eng.tick())  # minimal telemetry still sent

    def test_damaged_golden_core_is_relocated(self):
        eng = quiet_engine()
        eng.boot()
        for b in range(4, sim.NUM_BLOCKS):
            if b != 12:
                eng.mem.inject_stuck_at(b, 0)
        eng.mem.inject_stuck_at(sim.GOLDEN_BLOCK, 1)
        eng.scrub()
        self.assertTrue(eng.golden_active)
        self.assertEqual(eng.golden_block, 12)
        self.assertEqual(eng.mem.read_block(12), golden_image())
        self.assertTrue(eng.tick())

    def test_total_loss_including_golden_core_is_reported(self):
        eng = quiet_engine()
        eng.boot()
        for b in range(3, sim.NUM_BLOCKS):
            eng.mem.inject_stuck_at(b, 0)
        eng.scrub()
        self.assertTrue(eng.system_failed)
        self.assertFalse(eng.tick())


class TestWatchdogScenario(unittest.TestCase):
    def test_watchdog_crash_loops_on_permanent_fault(self):
        mem = Memory()
        mem.write_block(4, task_image("TELEMETRY"))
        wd = StandardWatchdogSystem(mem, app_block=4, verbose=False)
        res = wd.run(3, lambda m: m.inject_stuck_at(4, 0), 10)
        self.assertFalse(res["recovered"])
        self.assertGreater(res["crashes"], 3)
        self.assertLess(res["telemetry_uptime_pct"], 50.0)

    def test_watchdog_is_fine_without_faults(self):
        mem = Memory()
        mem.write_block(4, task_image("TELEMETRY"))
        wd = StandardWatchdogSystem(mem, app_block=4, verbose=False)
        res = wd.run(3, lambda m: None, 5)
        self.assertTrue(res["recovered"])
        self.assertEqual(res["telemetry_uptime_pct"], 100.0)


class TestDemoRuns(unittest.TestCase):
    def test_demo_runs_cleanly(self):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = sim.main()
        out = buf.getvalue()
        self.assertEqual(rc, 0)
        self.assertIn("SCENARIO A", out)
        self.assertIn("SCENARIO B", out)
        self.assertIn("SUMMARY KPI TABLE", out)
        self.assertIn("GOLDEN CORE SAFE MODE", out)


if __name__ == "__main__":
    unittest.main()
