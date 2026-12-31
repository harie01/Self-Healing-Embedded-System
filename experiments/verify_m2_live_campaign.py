#!/usr/bin/env python3
"""Verify a freshly generated, source-pinned M2 complete-health-cycle campaign."""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dir", type=Path, required=True, help="M2 campaign output directory")
    args = parser.parse_args()
    folder = args.dir if args.dir.is_absolute() else ROOT / args.dir
    manifest_path = folder / "build_manifest.json"
    if not manifest_path.is_file():
        print("[FAIL] missing build_manifest.json")
        return 1
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    errors = []

    for filename, key in (("raw_trials.csv", "raw_trials_sha256"),
                          ("summary.json", "summary_sha256"),
                          ("REPORT.md", "report_sha256")):
        path = folder / filename
        if not path.is_file() or sha256(path) != manifest.get(key):
            errors.append(f"{filename} hash mismatch or missing")

    for relative, expected in manifest.get("source_sha256", {}).items():
        path = ROOT / relative
        if not path.is_file() or sha256(path) != expected:
            errors.append(f"source hash mismatch: {relative}")

    harness = ROOT / "experiments" / "run_m2_comparative.py"
    if not harness.is_file() or sha256(harness) != manifest.get("harness_sha256"):
        errors.append("M2 harness hash mismatch")

    library = ROOT / manifest.get("library_path", "")
    if not library.is_file() or sha256(library) != manifest.get("library_sha256"):
        errors.append("compiled library hash mismatch")

    summary = json.loads((folder / "summary.json").read_text(encoding="utf-8"))
    if summary.get("total_trials") != manifest.get("total_trials"):
        errors.append("summary/manifest total trial mismatch")
    if summary.get("base_seed") != manifest.get("base_seed"):
        errors.append("summary/manifest seed mismatch")

    with (folder / "raw_trials.csv").open("r", encoding="utf-8-sig", newline="") as handle:
        rows = list(csv.DictReader(handle))
    expected_rows = (manifest.get("trials_per_scenario_per_architecture", 0) *
                     len(manifest.get("scenarios", [])) *
                     len(manifest.get("architectures", [])))
    if len(rows) != expected_rows or len(rows) != manifest.get("total_trials"):
        errors.append(f"row count mismatch: got {len(rows)}, expected {expected_rows}")
    if rows:
        groups = {}
        for row in rows:
            key = (row["scenario"], row["architecture"])
            groups[key] = groups.get(key, 0) + 1
        expected_groups = {(scenario, architecture)
                           for scenario in manifest["scenarios"]
                           for architecture in manifest["architectures"]}
        if set(groups) != expected_groups:
            errors.append("scenario/architecture coverage mismatch")
        if any(count != manifest["trials_per_scenario_per_architecture"] for count in groups.values()):
            errors.append("unequal trial counts across scenario/architecture groups")
        if sum(int(row["silent_corruption"]) for row in rows) != 0:
            errors.append("silent-corruption observation in complete-health-cycle campaign")
        for row in rows:
            if row["architecture"] == "aegismem":
                scenario = row["scenario"]
                if scenario != "active_and_backup_corrupt" and int(row["all_target_data_valid"]) != 1:
                    errors.append(f"AegisMem application data failed verification: {scenario} seed={row['seed']}")
                    break
                if scenario == "bad_first_spare" and (
                    int(row["bad_spares_rejected"]) < 1 or int(row["relocations_succeeded"]) < 1
                ):
                    errors.append(f"bad-first-spare scenario did not reject and replace: seed={row['seed']}")
                    break
                if scenario == "permanent_stuck_at" and int(row["relocations_succeeded"]) < 1:
                    errors.append(f"persistent stuck-at scenario did not relocate: seed={row['seed']}")
                    break
                if scenario == "two_critical_blocks" and int(row["relocations_succeeded"]) < 2:
                    errors.append(f"two-critical-block scenario did not relocate both blocks: seed={row['seed']}")
                    break
                if scenario == "active_and_backup_corrupt" and int(row["fail_closed"]) != 1:
                    errors.append(f"unrecoverable active+backup corruption was not fail-closed: seed={row['seed']}")
                    break
            if int(row["successful_recovery"]) and not (
                int(row["all_target_data_valid"]) and int(row["telemetry_alive"]) and
                not int(row["hard_crash"]) and not int(row["recovery_pending_exhausted"])
            ):
                errors.append("inconsistent successful-recovery classification")
                break

    if errors:
        for error in errors:
            print("[FAIL]", error)
        return 1

    print(f"[PASS] M2 current-source campaign: {len(rows)} complete-health-cycle trials")
    print("[PASS] raw data, summary, report, C sources, harness and compiled library are hash-consistent")
    print("[PASS] scenario coverage is complete; zero silent corruption; recovery labels are consistent")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
