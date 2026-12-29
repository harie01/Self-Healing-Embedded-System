import unittest
from tools.engineering.power_budget import default_manifest,estimate
from tools.engineering.failure_domains import ARCHITECTURE,analyze
class PowerTests(unittest.TestCase):
 def test_default_is_incomplete_not_fake_pass(self):
  r=estimate(default_manifest()); self.assertEqual(r["status"],"INCOMPLETE"); self.assertFalse(r["pass_claim_permitted"]); self.assertTrue(r["missing_inputs"])
 def test_default_profile_accounts_for_watchdog_pulldown_current(self):
  r=estimate(default_manifest())
  self.assertAlmostEqual(r["known_average_current_mA"],2.64)
  self.assertGreater(r["known_component_peak_sum_current_mA"],19.0)
  self.assertEqual(r["status"],"INCOMPLETE")
  self.assertFalse(r["pass_claim_permitted"])
 def test_complete_manifest_calculates_average(self):
  m={"supply_voltage_v":3.3,"limit_w":0.1,"components":[{"name":"x","modes":[{"name":"idle","current_mA":1,"duty_cycle":.5},{"name":"run","current_mA":3,"duty_cycle":.5}]}]}
  r=estimate(m); self.assertEqual(r["status"],"PASS"); self.assertAlmostEqual(r["known_average_power_w"],.0066)
 def test_peak_power_limit_is_enforced_even_when_average_is_low(self):
  m={"supply_voltage_v":3.3,"limit_w":0.1,"components":[{"name":"x","modes":[{"name":"idle","current_mA":1,"duty_cycle":.99},{"name":"pulse","current_mA":100,"duty_cycle":.01}]}]}
  self.assertEqual(estimate(m)["status"],"FAIL")
 def test_incomplete_duty_cycle_fails_closed(self):
  m={"supply_voltage_v":3.3,"limit_w":2,"components":[{"name":"x","modes":[{"name":"idle","current_mA":1,"duty_cycle":.4}]}]}
  self.assertEqual(estimate(m)["status"],"INCOMPLETE")
class DomainTests(unittest.TestCase):
 def test_mcu_and_power_are_total_cut_sets(self):
  r=analyze(); d={x["failed_domain"]:x for x in r["single_domain_impacts"]}
  self.assertEqual(d["MCU"]["lost_service_count"],r["service_count"]); self.assertEqual(d["POWER_3V3"]["lost_service_count"],r["service_count"])
 def test_fram_failure_takes_down_all_logical_replicas(self):
  r=analyze(); d=next(x for x in r["single_domain_impacts"] if x["failed_domain"]=="FRAM_DIE")
  self.assertIn("journal_quorum_and_mapping_commit",d["lost_services"])
  self.assertEqual({r["logical_replica_placement"][f"journal_replica_{i}"] for i in range(3)},{"FRAM_DIE"})
 def test_spi_failure_leaves_uart_diagnostics(self):
  d=next(x for x in analyze()["single_domain_impacts"] if x["failed_domain"]=="SPI_BUS")
  self.assertNotIn("uart_service_diagnostics",d["lost_services"])
if __name__=="__main__": unittest.main()
