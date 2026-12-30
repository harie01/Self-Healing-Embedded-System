#!/usr/bin/env python3
"""Validate regenerated experiment artifacts and their arithmetic, not mere file existence."""
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
summary_path = ROOT / "results" / "data" / "experiment_summary.json"
csv_path = ROOT / "results" / "data" / "power_loss_and_tmr_stress.csv"

def require(condition, message):
    if not condition:
        raise SystemExit(f"FAIL: {message}")

summary = json.loads(summary_path.read_text(encoding="utf-8"))
require(summary.get("simulated") is True, "experiment provenance must remain simulated")
stress = summary.get("stress_tests")
require(isinstance(stress, list) and len(stress) == 6, "expected power-cut, four TMR, and transient-threshold rows")
power = next((row for row in stress if row.get("stress_test") == "Power-Loss Torn Write (ops 1..15)"), None)
require(power is not None, "power-cut row missing")
require(power.get("trials") == 300, "power-cut trial count changed unexpectedly")
for field in ("survived_trials", "brick_trials"):
    require(isinstance(power.get(field), int), f"{field} raw count missing")
require(power["survived_trials"] + power["brick_trials"] == power["trials"], "power-cut counts do not sum to trials")
require(math.isclose(power["integrity_retained_pct"], round(100 * power["survived_trials"] / power["trials"], 2)), "survival percentage does not match raw counts")
require(math.isclose(power["brick_rate_pct"], round(100 * power["brick_trials"] / power["trials"], 2)), "brick percentage does not match raw counts")
for replicas in range(4):
    row = next((r for r in stress if r.get("stress_test") == f"TMR FRAM Replica Corruption ({replicas}/3 replicas)"), None)
    require(row is not None and row.get("trials") == 100, f"TMR {replicas}/3 row missing or wrong trial count")
    require(row.get("integrity_retained_pct", -1) + row.get("brick_rate_pct", -1) == 100.0, f"TMR {replicas}/3 percentages do not sum to 100")
transient = next((r for r in stress if r.get("stress_test", "").startswith("Repeated transient-correction threshold")), None)
require(transient is not None and transient.get("trials") == 50, "transient threshold row missing")
require("not a physical wear-out test" in transient["stress_test"], "transient campaign is mislabeled as physical wear-out")
require(csv_path.is_file(), "raw stress CSV missing")
print("PASS: experiment artifacts, raw counts, arithmetic, TMR coverage and provenance verified")
