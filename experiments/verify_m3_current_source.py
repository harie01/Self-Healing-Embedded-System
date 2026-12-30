#!/usr/bin/env python3
"""Verify a source-built M3 sequential-fault campaign and its provenance bundle."""
from __future__ import annotations

import argparse
import csv
import hashlib
import importlib.util
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RUNNER = ROOT / "experiments" / "run_m3_sequential.py"
SPEC = importlib.util.spec_from_file_location("m3_runner", RUNNER)
M3 = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M3)


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dir", type=Path, required=True, help="M3 output directory")
    args = parser.parse_args()
    folder = args.dir if args.dir.is_absolute() else ROOT / args.dir
    raw_path = folder / "raw_trials.csv"
    summary_path = folder / "summary.json"
    errors = []

    if not raw_path.is_file() or not summary_path.is_file():
        print("[FAIL] raw_trials.csv and summary.json are both required")
        return 1

    manifest = json.loads(summary_path.read_text(encoding="utf-8"))
    if sha256(raw_path) != manifest.get("raw_trials_sha256"):
        errors.append("raw CSV SHA-256 mismatch")

    for relative, expected in manifest.get("source_sha256", {}).items():
        path = ROOT / relative
        if not path.is_file() or sha256(path) != expected:
            errors.append(f"source hash mismatch: {relative}")

    harness_expected = manifest.get("harness_sha256", {})
    for key, relative in (("m2_harness", "experiments/run_m2_comparative.py"),
                          ("m3_runner", "experiments/run_m3_sequential.py")):
        path = ROOT / relative
        if not path.is_file() or sha256(path) != harness_expected.get(key):
            errors.append(f"harness hash mismatch: {relative}")

    library_path = ROOT / manifest.get("library_path", "")
    if not library_path.is_file() or sha256(library_path) != manifest.get("library_sha256"):
        errors.append("compiled library path/hash mismatch")

    rows = []
    with raw_path.open("r", encoding="utf-8-sig", newline="") as handle:
        for row in csv.DictReader(handle):
            for key in M3.NUMERIC_FIELDS:
                row[key] = int(row[key])
            rows.append(row)

    if len(rows) != manifest.get("total_trials"):
        errors.append(f"trial count mismatch: CSV={len(rows)} manifest={manifest.get('total_trials')}")

    expected_total = manifest.get("max_faults", 0) * manifest.get("trials_per_k", 0) * len(M3.M2.MODES)
    if len(rows) != expected_total:
        errors.append(f"campaign is incomplete: expected {expected_total} rows, found {len(rows)}")

    for row in rows:
        # Baselines terminate early by design: watchdog-only stops after its
        # first fatal event; dual-bank stops after its second copy is lost.
        # AegisMem must accept every scheduled event for this <=16-event campaign.
        mode = row["mode_id"]
        expected_applied = (
            row["faults_k"] if mode == M3.MODE_AEGISMEM
            else min(row["faults_k"], 2) if mode == M3.MODE_DUAL_BANK
            else min(row["faults_k"], 1)
        )
        if row["faults_applied"] != expected_applied:
            errors.append(
                f"fault application count mismatch: architecture={row['architecture']} "
                f"k={row['faults_k']} applied={row['faults_applied']} expected={expected_applied} "
                f"seed={row['seed']}"
            )
            break
        if row["silent_corruption"]:
            errors.append(f"silent corruption observed: k={row['faults_k']} seed={row['seed']}")
            break
        if row["successful_recovery"] and not (
            row["telemetry_alive"] and row["final_verified"] and row["final_sys_state"] != 7
        ):
            errors.append(f"invalid recovery classification: k={row['faults_k']} seed={row['seed']}")
            break

    recomputed = M3.summarize(rows)
    if recomputed != manifest.get("summary"):
        errors.append("summary metrics do not match the raw trial rows")

    if errors:
        for error in errors:
            print("[FAIL]", error)
        return 1

    print(f"[PASS] M3 current-source campaign: {len(rows)} paired trials")
    print("[PASS] raw CSV, compiled library, C sources, harnesses and summary are hash-consistent")
    print("[PASS] every scheduled fault was applied; no silent corruption; recovery labels verified")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
