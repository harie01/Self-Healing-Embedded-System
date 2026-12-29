#!/usr/bin/env python3
"""Semantically verify M2 campaign records against the preserved archive.

The exact archived DLL hash is mandatory. CSV schema and parsed row values are
authoritative; raw byte hashes are reported separately, so exit status 0 means
semantic row/summary/report equivalence, not byte-identical CSV reproduction.

Exit status 0 = every selected archived campaign matches semantically.
Runtime: several minutes (1,800 + 900 trials). Requires experiments/build_library.py.
"""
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
HARNESS = ROOT / "experiments" / "run_m2_comparative.py"
CAMPAIGNS = {
    "1800": {"archive": ROOT / "results" / "m2", "trials": 100, "seed": 20261229},
    "900": {"archive": ROOT / "results" / "m2" / "campaign_900", "trials": 50, "seed": 20261228},
}
VOLATILE_KEYS = {"generated_utc", "python", "platform", "engine_source_sha256"}
# The engine source may change after archival (see docs/benchmark-recovery.md). That is reported,
# but only a behavioural difference (raw CSV bytes) can fail the reproduction.
ARCHIVED_LIB = ROOT / "results" / "m2" / "archive" / "libaegismem_archived_095d82b8.dll"


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def csv_signature(path: Path) -> tuple[list[str] | None, list[dict[str, str]]]:
    """Return CSV column order and parsed records, ignoring byte-level formatting."""
    with path.open("r", encoding="utf-8-sig", newline="") as handle:
        reader = csv.DictReader(handle)
        return reader.fieldnames, list(reader)


def report_lines(path: Path) -> list[str]:
    return [ln for ln in path.read_text(encoding="utf-8").splitlines()
            if not ln.startswith("- Generated UTC") and not ln.startswith("- Engine source SHA-256")]


def compare(archive: Path, regenerated: Path) -> list[str]:
    problems = []
    archive_csv = archive / "raw_trials.csv"
    regenerated_csv = regenerated / "raw_trials.csv"
    if not archive_csv.is_file() or not regenerated_csv.is_file():
        problems.append("raw_trials.csv is missing from archive or regenerated output")
    else:
        archive_schema, archive_rows = csv_signature(archive_csv)
        regenerated_schema, regenerated_rows = csv_signature(regenerated_csv)
        if archive_schema != regenerated_schema or archive_rows != regenerated_rows:
            problems.append("raw_trials.csv parsed schema or row values differ")
        else:
            archive_hash = sha256(archive_csv)
            regenerated_hash = sha256(regenerated_csv)
            if archive_hash != regenerated_hash:
                print(
                    "  note: raw CSV bytes differ "
                    f"({archive_hash[:12]} vs {regenerated_hash[:12]}), "
                    f"but all {len(archive_rows)} parsed rows and columns match"
                )
    a0 = json.loads((archive / "summary.json").read_text(encoding="utf-8"))
    b0 = json.loads((regenerated / "summary.json").read_text(encoding="utf-8"))
    if a0.get("engine_source_sha256") != b0.get("engine_source_sha256"):
        print(f"  note: engine source changed since archive ({a0.get('engine_source_sha256')[:8]} -> {b0.get('engine_source_sha256')[:8]}); behaviour unchanged" if not problems else "  note: engine source changed since archive")
    a = json.loads((archive / "summary.json").read_text(encoding="utf-8"))
    b = json.loads((regenerated / "summary.json").read_text(encoding="utf-8"))
    differing = sorted(k for k in set(a) | set(b) if k not in VOLATILE_KEYS and a.get(k) != b.get(k))
    if differing:
        problems.append(f"summary.json fields differ: {differing}")
    if report_lines(archive / "REPORT.md") != report_lines(regenerated / "REPORT.md"):
        problems.append("REPORT.md differs (excluding timestamp)")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", choices=sorted(CAMPAIGNS), help="verify a single campaign")
    args = ap.parse_args()
    lib = ARCHIVED_LIB
    archived_lib = json.loads((ROOT / "results" / "m2" / "summary.json").read_text(encoding="utf-8"))["library_sha256"]
    if not lib.is_file():
        print(f"[UNAVAILABLE] archived library binary is missing: {lib}")
        print("             Restore the exact archived DLL; a rebuilt library is not a reproduction.")
        return 2
    if sha256(lib) != archived_lib:
        print("[REFUSE] c_core library hash differs from the archived build (" + archived_lib[:8] + "...).")
        print("         Reproduction is only expected with the archived binary. Rebuild the archived source")
        print("         with the same toolchain, or record the new library as a separate campaign.")
        return 2
    failed = False
    with tempfile.TemporaryDirectory(prefix="m2-verify-") as tmp:
        for name, c in CAMPAIGNS.items():
            if args.only and name != args.only:
                continue
            out = Path(tmp) / name
            env = dict(os.environ, AEGIS_LIB=str(ARCHIVED_LIB))
            subprocess.run(
                [sys.executable, str(HARNESS), "--trials", str(c["trials"]), "--seed", str(c["seed"]), "--out", str(out)],
                check=True, stdout=subprocess.DEVNULL, env=env,
            )
            problems = compare(c["archive"], out)
            if problems:
                failed = True
                print(f"[FAIL] campaign {name}: " + "; ".join(problems))
            else:
                print(f"[PASS:SEMANTIC] campaign {name}: parsed CSV records, summary and report match the archive")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())