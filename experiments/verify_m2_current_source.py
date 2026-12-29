#!/usr/bin/env python3
"""Verify the current-source M2 bundle; optionally replay both campaigns from its archived DLL."""
from __future__ import annotations
import argparse
import csv
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / "results" / "m2" / "current_source_2026-12-29"
MANIFEST = BASE / "build_manifest.json"
HARNESS = ROOT / "experiments" / "run_m2_comparative.py"
CAMPAIGNS = {"1800": BASE, "900": BASE / "campaign_900"}
VOLATILE_SUMMARY_KEYS = {"generated_utc", "python", "platform"}


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def csv_signature(path: Path):
    with path.open("r", encoding="utf-8-sig", newline="") as handle:
        reader = csv.DictReader(handle)
        return reader.fieldnames, list(reader)


def normalized_summary(path: Path):
    data = json.loads(path.read_text(encoding="utf-8"))
    return {k: v for k, v in data.items() if k not in VOLATILE_SUMMARY_KEYS}


def report_lines(path: Path):
    return [line for line in path.read_text(encoding="utf-8").splitlines()
            if not line.startswith("- Generated UTC")]


def compare_campaign(archive: Path, regenerated: Path):
    problems = []
    if csv_signature(archive / "raw_trials.csv") != csv_signature(regenerated / "raw_trials.csv"):
        problems.append("raw CSV schema or parsed rows differ")
    if normalized_summary(archive / "summary.json") != normalized_summary(regenerated / "summary.json"):
        problems.append("summary metrics/metadata differ (excluding generation time and host identity)")
    if report_lines(archive / "REPORT.md") != report_lines(regenerated / "REPORT.md"):
        problems.append("report differs (excluding generation timestamp)")
    return problems


def verify_bundle(verify_sources: bool = True):
    problems = []
    if not MANIFEST.is_file():
        return [f"missing build manifest: {MANIFEST}"]
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    library = ROOT / manifest["build"]["archived_copy"]
    if not library.is_file():
        problems.append(f"missing archived source-built DLL: {library}")
    elif sha256(library) != manifest["build"]["library_sha256"]:
        problems.append("archived source-built DLL SHA-256 mismatch")
    if verify_sources:
        for relative, expected in manifest["build"]["source_sha256"].items():
            path = ROOT / relative
            if not path.is_file() or sha256(path) != expected:
                problems.append(f"source hash mismatch or missing file: {relative}")
    for key, folder in CAMPAIGNS.items():
        record = manifest["campaigns"][key]
        for filename, hash_key in (("raw_trials.csv", "raw_trials_sha256"),
                                   ("summary.json", "summary_sha256"),
                                   ("REPORT.md", "report_sha256")):
            path = folder / filename
            if not path.is_file() or sha256(path) != record[hash_key]:
                problems.append(f"campaign {key}: {filename} hash mismatch or missing")
        summary = json.loads((folder / "summary.json").read_text(encoding="utf-8"))
        if (summary["total_trials"] != record["total_trials"] or
                summary["trials_per_scenario_per_architecture"] != record["trials_per_scenario_per_architecture"] or
                summary["base_seed"] != record["seed"]):
            problems.append(f"campaign {key}: trial count or seed differs from manifest")
    return problems


def replay_bundle():
    if os.name != "nt":
        return ["replay requires Windows because the archived library is a Windows DLL"]
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    library = ROOT / manifest["build"]["archived_copy"]
    problems = []
    with tempfile.TemporaryDirectory(prefix="aegismem-m2-replay-") as tmp:
        for key, archive in CAMPAIGNS.items():
            record = manifest["campaigns"][key]
            output = Path(tmp) / key
            env = dict(os.environ, AEGIS_LIB=str(library))
            subprocess.run([sys.executable, str(HARNESS), "--complete-health-cycle",
                            "--trials", str(record["trials_per_scenario_per_architecture"]), "--seed", str(record["seed"]),
                            "--out", str(output)], check=True, stdout=subprocess.DEVNULL, env=env)
            found = compare_campaign(archive, output)
            if found:
                problems.append(f"campaign {key}: " + "; ".join(found))
            else:
                print(f"[PASS:REPLAY] campaign {key}: all parsed trial rows, summary metrics and report match")
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--replay", action="store_true", help="rerun 2,700 trials using the exact archived source-built DLL")
    parser.add_argument("--historical", action="store_true",
                        help="verify the archived DLL and datasets without comparing old source hashes to the current checkout")
    args = parser.parse_args()
    problems = verify_bundle(verify_sources=not args.historical)
    if problems:
        for problem in problems: print("[FAIL]", problem)
        return 1
    if args.historical:
        print("[PASS:HISTORICAL] archived DLL, raw CSVs, summaries and reports match; recorded source hashes are retained as historical metadata")
    else:
        print("[PASS:ARTIFACTS] DLL, source files, raw CSVs, summaries and reports match the build manifest")
    if args.replay:
        problems = replay_bundle()
        if problems:
            for problem in problems: print("[FAIL:REPLAY]", problem)
            return 1
        print("[PASS:REPLAY] both campaigns reproduced from the archived source-built DLL")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
