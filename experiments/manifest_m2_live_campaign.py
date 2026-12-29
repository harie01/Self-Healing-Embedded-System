#!/usr/bin/env python3
"""Create a source/library/data manifest for a freshly generated M2 campaign."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import platform
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE_FILES = (
    "c_core/src/aegismem_cli.c",
    "c_core/src/aegismem_ecc.c",
    "c_core/src/aegismem_engine.c",
    "c_core/src/aegismem_journal.c",
    "c_core/src/aegismem_phys_layout.c",
    "c_core/src/aegismem_sim_hal.c",
    "c_core/include/aegismem_ecc.h",
    "c_core/include/aegismem_engine.h",
    "c_core/include/aegismem_hal.h",
    "c_core/include/aegismem_journal.h",
    "c_core/include/aegismem_phys_layout.h",
    "c_core/include/aegismem_storage.h",
    "c_core/include/aegismem_types.h",
)


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dir", type=Path, required=True, help="M2 campaign output directory")
    args = parser.parse_args()
    folder = args.dir if args.dir.is_absolute() else ROOT / args.dir
    required = ("raw_trials.csv", "summary.json", "REPORT.md")
    missing = [name for name in required if not (folder / name).is_file()]
    if missing:
        raise SystemExit("missing campaign outputs: " + ", ".join(missing))

    import sys
    sys.path.insert(0, str(ROOT / "experiments"))
    import run_m2_comparative as m2

    summary = json.loads((folder / "summary.json").read_text(encoding="utf-8"))
    library = Path(m2.LIB)
    manifest = {
        "manifest_schema_version": 1,
        "campaign_id": "m2-current-source-complete-health-cycle",
        "evidence_class": "compiled host C-engine simulation; not physical measurement",
        "git_commit": os.environ.get("GITHUB_SHA"),
        "git_ref": os.environ.get("GITHUB_REF_NAME"),
        "mode": "complete-health-cycle",
        "base_seed": summary["base_seed"],
        "trials_per_scenario_per_architecture": summary["trials_per_scenario_per_architecture"],
        "scenarios": summary["scenarios"],
        "architectures": list(summary["architectures"].values()),
        "architecture_mode_ids": summary["architectures"],
        "total_trials": summary["total_trials"],
        "library_path": os.path.relpath(library, ROOT),
        "library_sha256": sha256(library),
        "source_sha256": {relative: sha256(ROOT / relative) for relative in SOURCE_FILES},
        "harness_sha256": sha256(ROOT / "experiments" / "run_m2_comparative.py"),
        "raw_trials_sha256": sha256(folder / "raw_trials.csv"),
        "summary_sha256": sha256(folder / "summary.json"),
        "report_sha256": sha256(folder / "REPORT.md"),
        "python": platform.python_version(),
        "platform": platform.platform(),
    }
    (folder / "build_manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"[PASS:MANIFEST] {manifest['total_trials']} M2 trials; source, library and output hashes recorded")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
