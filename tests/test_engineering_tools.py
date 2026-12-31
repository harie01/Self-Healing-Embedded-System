import unittest

from tools.engineering.power_budget import default_manifest, estimate
from tools.engineering.failure_domains import ARCHITECTURE, analyze, analyze_candidate


class PowerTests(unittest.TestCase):
    def test_checked_in_rev_b2j_manifest_matches_estimator(self):
        import json
        from pathlib import Path
        manifest_path = Path(__file__).resolve().parents[1] / "hardware" / "power_budget_rev_b2j.json"
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        report = estimate(manifest)
        self.assertEqual(report["complete_node_compliance_status"], "INCOMPLETE")
        self.assertFalse(report["pass_claim_permitted"])
        self.assertAlmostEqual(report["known_load_peak_subtotal_power_w"], 0.108880369, places=6)
        self.assertEqual(report["design_envelope_status"], "PASS_CONDITIONAL")
        self.assertAlmostEqual(report["input_power_envelope"]["maximum_input_power_w"], 1.65, places=6)
        self.assertAlmostEqual(report["input_power_envelope"]["compliance_margin_w"], 0.35, places=6)

    def test_usb_input_envelope_is_conditional_and_below_two_watts(self):
        report = estimate(default_manifest())
        envelope = report["input_power_envelope"]
        self.assertEqual(report["design_envelope_status"], "PASS_CONDITIONAL")
        self.assertAlmostEqual(envelope["maximum_input_power_w"], 1.65, places=6)
        self.assertAlmostEqual(envelope["compliance_margin_w"], 0.35, places=6)
        self.assertEqual(report["complete_node_compliance_status"], "INCOMPLETE")
        self.assertFalse(report["pass_claim_permitted"])

    def test_usb_envelope_over_two_watts_fails_design_bound(self):
        manifest = default_manifest()
        manifest["input_power_envelope"]["max_input_current_mA"] = 400.0
        report = estimate(manifest)
        self.assertEqual(report["design_envelope_status"], "FAIL")
        self.assertEqual(report["complete_node_compliance_status"], "INCOMPLETE")

    def test_usb_envelope_without_conditions_is_not_established(self):
        manifest = default_manifest()
        manifest["input_power_envelope"]["conditions"] = ""
        report = estimate(manifest)
        self.assertEqual(report["design_envelope_status"], "NOT_ESTABLISHED")

    def test_default_is_incomplete_not_fake_pass(self):
        report = estimate(default_manifest())
        self.assertEqual(report["complete_node_compliance_status"], "INCOMPLETE")
        self.assertFalse(report["pass_claim_permitted"])
        self.assertTrue(report["missing_model_inputs"])
        self.assertTrue(report["measurement_errors"])

    def test_rev_b2j_known_load_subtotal_includes_board_resistors_and_leds(self):
        report = estimate(default_manifest())
        self.assertAlmostEqual(report["known_load_peak_subtotal_current_mA"], 30.244547, places=5)
        self.assertAlmostEqual(report["known_load_peak_subtotal_power_w"], 0.108880, places=5)
        self.assertEqual(report["datasheet_peak_model_status"], "INCOMPLETE")

    def test_carrier_only_model_cannot_claim_complete_node_compliance(self):
        manifest = default_manifest()
        manifest["measurements"] = self.complete_measurements()
        report = estimate(manifest)
        self.assertEqual(report["physical_measurement_status"], "INCOMPLETE")
        self.assertEqual(report["complete_node_compliance_status"], "INCOMPLETE")
        self.assertFalse(report["pass_claim_permitted"])

    def test_complete_node_measurement_set_can_pass_with_uncertainty_margin(self):
        manifest = self.complete_manifest()
        report = estimate(manifest)
        self.assertEqual(report["physical_measurement_status"], "PASS")
        self.assertEqual(report["complete_node_compliance_status"], "PASS")
        self.assertTrue(report["pass_claim_permitted"])

    def test_measured_peak_over_limit_fails(self):
        manifest = self.complete_manifest()
        manifest["measurements"][3]["peak_current_mA"] = 500.0
        report = estimate(manifest)
        self.assertEqual(report["physical_measurement_status"], "FAIL")
        self.assertEqual(report["complete_node_compliance_status"], "FAIL")

    def test_uncertainty_is_included_in_measured_power(self):
        manifest = self.complete_manifest()
        record = manifest["measurements"][0]
        record["input_voltage_v"] = 5.0
        record["average_current_mA"] = 390.0
        record["peak_current_mA"] = 390.0
        record["uncertainty_percent"] = 3.0
        report = estimate(manifest)
        self.assertEqual(report["physical_measurement_status"], "FAIL")

    def test_measurement_without_current_calibration_is_incomplete(self):
        manifest = self.complete_manifest()
        manifest["measurements"][0]["calibration_status"] = "not-verified"
        report = estimate(manifest)
        self.assertEqual(report["physical_measurement_status"], "INCOMPLETE")

    @staticmethod
    def complete_measurements():
        rows = []
        for mode in ("idle", "nominal", "recovery", "worst_case"):
            rows.append({
                "mode": mode,
                "input_voltage_v": 5.0,
                "average_current_mA": 30.0,
                "peak_current_mA": 60.0,
                "uncertainty_percent": 2.0,
                "instrument": "calibrated power analyzer",
                "calibration_status": "in-date",
                "temperature_c": 25,
                "configuration": "complete node; documented test configuration",
                "date_utc": "2026-12-29T00:00:00Z",
                "boundary": "complete_node_input"
            })
        return rows

    @classmethod
    def complete_manifest(cls):
        manifest = {
            "schema_version": 2,
            "profile": "synthetic test fixture only",
            "system_boundary": "complete_node_input",
            "requirement_boundary": "complete_node_input",
            "supply_voltage_v_max": 5.0,
            "limit_w": 2.0,
            "required_measurement_modes": ["idle", "nominal", "recovery", "worst_case"],
            "components": [{
                "name": "synthetic complete node",
                "peak_current_mA": 100.0,
                "average_current_mA": 50.0,
                "source": "synthetic test fixture",
                "notes": "not project measurement"
            }],
            "measurements": cls.complete_measurements()
        }
        return manifest


class DomainTests(unittest.TestCase):
    def test_mcu_and_power_are_total_cut_sets(self):
        result = analyze()
        domains = {item["failed_domain"]: item for item in result["single_domain_impacts"]}
        self.assertEqual(domains["MCU"]["lost_service_count"], result["service_count"])
        self.assertEqual(domains["POWER_3V3"]["lost_service_count"], result["service_count"])

    def test_each_fram_die_failure_preserves_two_of_three_quorum(self):
        result = analyze()
        domains = {item["failed_domain"]: item for item in result["single_domain_impacts"]}
        for domain in ("FRAM_R0_SPI3", "FRAM_R1_SPI1", "FRAM_R2_I2C1"):
            self.assertNotIn("journal_quorum_and_mapping_commit", domains[domain]["lost_services"])
            self.assertEqual(domains[domain]["lost_service_count"], 0)
        self.assertEqual(
            {result["logical_replica_placement"][f"journal_replica_{index}"] for index in range(3)},
            {"FRAM_R0_SPI3", "FRAM_R1_SPI1", "FRAM_R2_I2C1"}
        )

    def test_bus_failure_matrix_preserves_quorum_and_exposes_spi1_payload_dependency(self):
        domains = {item["failed_domain"]: item for item in analyze()["single_domain_impacts"]}
        self.assertNotIn("journal_quorum_and_mapping_commit", domains["SPI1"]["lost_services"])
        self.assertIn("application_read_and_execute", domains["SPI1"]["lost_services"])
        self.assertIn("task_backup_recovery", domains["SPI1"]["lost_services"])
        self.assertNotIn("journal_quorum_and_mapping_commit", domains["SPI3"]["lost_services"])
        self.assertNotIn("journal_quorum_and_mapping_commit", domains["I2C1"]["lost_services"])
        self.assertNotIn("uart_service_diagnostics", domains["SPI1"]["lost_services"])

    def test_nor_failure_does_not_destroy_mcu_flash_golden_reference(self):
        result = analyze()
        domains = {item["failed_domain"]: item for item in result["single_domain_impacts"]}
        self.assertNotIn("golden_reference_integrity", domains["NOR_DIE"]["lost_services"])
        self.assertIn("golden_cache_maintenance", domains["NOR_DIE"]["lost_services"])
        self.assertEqual(result["logical_replica_placement"]["golden_core_reference"], "MCU_INTERNAL_FLASH")
        self.assertEqual(result["logical_replica_placement"]["golden_core_cache"], "NOR_DIE")

    def test_candidate_three_domain_journal_single_fault_matrix(self):
        candidate = analyze_candidate()
        cases = {item["failed_domain"]: item for item in candidate["single_failure_cases"]}
        for domain in ("FRAM_R0_SPI3", "FRAM_R1_SPI1", "FRAM_R2_I2C1", "SPI3", "SPI1", "I2C1"):
            self.assertTrue(cases[domain]["journal_quorum"], domain)
        self.assertFalse(cases["SPI1"]["recovery_transaction_possible"])
        self.assertTrue(cases["NOR_DIE"]["journal_quorum"])
        self.assertFalse(cases["NOR_DIE"]["recovery_transaction_possible"])
        self.assertTrue(cases["SPI3"]["recovery_transaction_possible"])
        self.assertTrue(cases["I2C1"]["recovery_transaction_possible"])
        self.assertFalse(cases["POWER_3V3"]["journal_quorum"])
        self.assertFalse(cases["MCU"]["recovery_transaction_possible"])

    def test_two_fram_failures_remove_quorum_and_block_commit(self):
        candidate = analyze_candidate()
        cases = candidate["double_fram_failure_cases"]
        self.assertEqual(len(cases), 3)
        for case in cases:
            self.assertEqual(len(case["remaining_replicas"]), 1)
            self.assertFalse(case["journal_quorum"])
            self.assertFalse(case["commit_allowed"])

    def test_split_brain_policy_is_explicit_and_fail_closed_without_majority(self):
        candidate = analyze_candidate()
        self.assertIn("two-of-three", candidate["split_brain_policy"])
        self.assertIn("fails closed", candidate["split_brain_policy"])


if __name__ == "__main__":
    unittest.main()
