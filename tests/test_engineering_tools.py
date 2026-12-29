import unittest

from tools.engineering.power_budget import default_manifest, estimate
from tools.engineering.failure_domains import ARCHITECTURE, analyze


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

    def test_fram_failure_takes_down_all_logical_replicas(self):
        result = analyze()
        domain = next(item for item in result["single_domain_impacts"]
                      if item["failed_domain"] == "FRAM_DIE")
        self.assertIn("journal_quorum_and_mapping_commit", domain["lost_services"])
        self.assertEqual(
            {result["logical_replica_placement"][f"journal_replica_{index}"] for index in range(3)},
            {"FRAM_DIE"}
        )

    def test_spi_failure_leaves_uart_diagnostics(self):
        domain = next(item for item in analyze()["single_domain_impacts"]
                      if item["failed_domain"] == "SPI_BUS")
        self.assertNotIn("uart_service_diagnostics", domain["lost_services"])


if __name__ == "__main__":
    unittest.main()
