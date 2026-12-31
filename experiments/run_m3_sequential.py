"""M3 discriminating scenario: consecutive permanent faults on the block serving task 0.

For k = 1..K faults: each fault corrupts whichever block currently serves task 0 with a
stuck-opposite bit (the same mechanism as the M2 permanent_stuck_at scenario), then the
engine ticks. A fault is counted as applied only when the simulator accepts the stuck-at injection.
Each relocation transaction is drained before the next event. AegisMem is evaluated through
its application-visible SECDED/CRC read path; raw media equality is reported separately.

Paired seeds: all three architectures receive the identical word/bit schedule per trial.
Evidence class: compiled host C-engine simulation (not physical hardware).

Usage:
    python experiments/run_m3_sequential.py --trials 100 --max-faults 6 --seed 20270101
"""
from __future__ import annotations

import argparse
import csv
import importlib.util
import random
import statistics
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MODE_WATCHDOG = 0
MODE_DUAL_BANK = 1
MODE_AEGISMEM = 2
_spec = importlib.util.spec_from_file_location("m2_harness", ROOT / "experiments" / "run_m2_comparative.py")
M2 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(M2)

FIELDS = [
    "scenario", "faults_k", "mode_id", "architecture", "seed",
    "faults_applied", "fault_blocks", "tick_rcs", "telemetry_alive", "final_active_block",
    "raw_active_verified", "final_verified", "final_sys_state", "successful_recovery", "telemetry_lost",
    "explicit_fail_closed", "silent_corruption",
    "relocations_succeeded", "bad_spares_rejected", "blocks_isolated", "journal_commits",
    "erase_count_delta", "simulated_elapsed_us", "injection_word_schedule", "injection_bit_schedule",
]


def trial(lib, mode, seed, k):
    rng = random.Random(seed)
    init_rc = int(lib.aegis_ffi_init(mode, 100000))
    if init_rc:
        raise RuntimeError(f"factory init failed: {init_rc}")
    # Every three-event group is applied to one active physical block. The
    # block is relocated after its third corrected event, so word indices may
    # be reused in later groups without stacking faults in the same physical
    # SECDED word. Within each group, use three distinct words.
    words = []
    while len(words) < k:
        words.extend(rng.sample(range(32), min(3, k - len(words))))
    schedule = [(word, 1 << rng.randrange(64)) for word in words]
    erase0 = M2.erases(lib)
    t0 = int(lib.aegis_ffi_get_sim_time_us())
    blocks, applied, rcs = [], [], []
    for word, bit in schedule:
        block = int(lib.aegis_ffi_get_task_active_block(0))
        inject_rc = M2.force_stuck_opposite_reference(lib, 0, block, word, bit)
        applied.append(inject_rc == 0)
        blocks.append(block)
        rc = int(lib.aegis_ffi_tick())
        rcs.append(rc)
        # The engine uses -12 (RECOVERY_PENDING) when a durable relocation
        # transaction must be resumed on a later health cycle. Never inject
        # the next fault into a mapping whose transaction is still pending.
        for _ in range(8):
            if rc != -12:
                break
            rc = int(lib.aegis_ffi_tick())
            rcs.append(rc)
        if rc not in (0, -12):
            break
    alive = bool(lib.aegis_ffi_is_telemetry_alive())
    final_active = int(lib.aegis_ffi_get_task_active_block(0))
    raw_verified = bool(lib.aegis_ffi_verify_task_block(0, final_active))
    # AegisMem serves data through SECDED + task CRC. Raw-media equality is
    # separately reported because a correctable stuck bit need not consume a
    # spare immediately. Baselines have no ECC-correcting application read path.
    verified = (bool(lib.aegis_ffi_verify_task_data(0)) if mode == 2 else raw_verified)
    sys_state = int(lib.aegis_ffi_get_sys_state())
    m = M2.metrics(lib)
    ok = alive and verified and (sys_state != 7)
    is_explicit_fc = (not verified) and (sys_state == 7)
    return {
        "scenario": "repeated_permanent_faults", "faults_k": k, "mode_id": mode,
        "architecture": M2.MODES[mode], "seed": seed,
        "faults_applied": sum(applied), "fault_blocks": "|".join(map(str, blocks)),
        "tick_rcs": "|".join(map(str, rcs)), "telemetry_alive": int(alive),
        "final_active_block": final_active, "raw_active_verified": int(raw_verified),
        "final_verified": int(verified), "final_sys_state": sys_state,
        "successful_recovery": int(ok), "telemetry_lost": int(not alive),
        "explicit_fail_closed": int(is_explicit_fc),
        "silent_corruption": int(alive and not verified and sys_state != 7),
        "relocations_succeeded": int(m.relocations_succeeded),
        "bad_spares_rejected": int(m.relocations_failed_bad_spare),
        "blocks_isolated": int(m.permanent_blocks_isolated),
        "journal_commits": int(m.journal_commits),
        "erase_count_delta": M2.erases(lib) - erase0,
        "simulated_elapsed_us": int(lib.aegis_ffi_get_sim_time_us()) - t0,
        "injection_word_schedule": "|".join(str(w) for w, _ in schedule),
        "injection_bit_schedule": "|".join(f"0x{b:016x}" for _, b in schedule),
    }


def _percentile(values, percentile):
    ordered = sorted(int(value) for value in values)
    if not ordered:
        return None
    rank = max(1, int((percentile * len(ordered)) + 0.999999999))
    return ordered[min(rank - 1, len(ordered) - 1)]


def summarize(rows):
    groups = defaultdict(list)
    for r in rows:
        groups[(int(r["faults_k"]), r["architecture"])].append(r)
    out = []
    for (k, arch), rs in sorted(groups.items(), key=lambda kv: (kv[0][0], kv[0][1])):
        n = len(rs)
        elapsed = [int(r["simulated_elapsed_us"]) for r in rs]
        out.append({
            "faults_k": k, "architecture": arch, "trials": n,
            "fault_schedule_conformant_pct": round(100.0 * sum(
                int(r["faults_applied"]) == (
                    k if arch == "aegismem" else min(k, 2) if arch == "dual_bank" else min(k, 1)
                ) for r in rs
            ) / n, 2),
            "raw_active_clean_pct": round(100.0 * sum(int(r["raw_active_verified"]) for r in rs) / n, 2),
            "ecc_corrected_data_available_pct": round(100.0 * sum(
                int(r["final_verified"]) and not int(r["raw_active_verified"]) for r in rs
            ) / n, 2),
            "survival_pct": round(100.0 * sum(int(r["successful_recovery"]) for r in rs) / n, 2),
            "telemetry_lost_pct": round(100.0 * sum(int(r["telemetry_lost"]) for r in rs) / n, 2),
            "explicit_fail_closed_pct": round(100.0 * sum(int(r["explicit_fail_closed"]) for r in rs) / n, 2),
            "silent_corruption": sum(int(r["silent_corruption"]) for r in rs),
            "mean_relocations": round(statistics.mean(int(r["relocations_succeeded"]) for r in rs), 3),
            "mean_bad_spares_rejected": round(statistics.mean(int(r["bad_spares_rejected"]) for r in rs), 3),
            "mean_journal_commits": round(statistics.mean(int(r["journal_commits"]) for r in rs), 3),
            "mean_erase_delta": round(statistics.mean(int(r["erase_count_delta"]) for r in rs), 3),
            "latency_p50_us": _percentile(elapsed, 0.50),
            "latency_p95_us": _percentile(elapsed, 0.95),
            "latency_max_us": max(elapsed) if elapsed else None,
        })
    return out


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

NUMERIC_FIELDS = (
    "faults_k", "mode_id", "seed", "faults_applied", "telemetry_alive",
    "final_active_block", "raw_active_verified", "final_verified", "final_sys_state",
    "successful_recovery", "telemetry_lost", "explicit_fail_closed",
    "silent_corruption", "relocations_succeeded",
    "bad_spares_rejected", "blocks_isolated", "journal_commits",
    "erase_count_delta", "simulated_elapsed_us",
)


def sha256_file(path):
    import hashlib
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--trials", type=int, default=100)
    ap.add_argument("--max-faults", type=int, default=6)
    ap.add_argument("--seed", type=int, default=20270101)
    ap.add_argument("--lib", type=Path, default=None, help="Override shared library path (preserves archived M2 DLL)")
    ap.add_argument("--out", type=Path, default=ROOT / "results" / "m3_sequential")
    a = ap.parse_args()
    if not (1 <= a.trials <= 10000) or not (1 <= a.max_faults <= 16):
        ap.error("--trials 1..10000 and --max-faults 1..16")
    if a.lib is not None:
        M2.LIB = a.lib if a.lib.is_absolute() else ROOT / a.lib
    lib = M2.bind()
    out = a.out if a.out.is_absolute() else ROOT / a.out
    out.mkdir(parents=True, exist_ok=True)
    rows = []
    for k in range(1, a.max_faults + 1):
        for ti in range(a.trials):
            seed = a.seed + k * 100000 + ti
            for mode in M2.MODES:
                rows.append(trial(lib, mode, seed, k))
    with (out / "raw_trials.csv").open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS)
        w.writeheader()
        w.writerows(rows)
    summary = summarize(rows)
    for s in summary:
        print(f"k={s['faults_k']:2d} {s['architecture']:13s} survival={s['survival_pct']:6.2f}% "
              f"explicit_fc={s['explicit_fail_closed_pct']:6.2f}% crash={s['telemetry_lost_pct']:6.2f}% "
              f"silent={s['silent_corruption']} "
              f"reloc={s['mean_relocations']}")
    import hashlib, json, os, platform
    source_hashes = {relative: sha256_file(ROOT / relative) for relative in SOURCE_FILES}
    harness_hashes = {
        "m2_harness": sha256_file(ROOT / "experiments" / "run_m2_comparative.py"),
        "m3_runner": sha256_file(ROOT / "experiments" / "run_m3_sequential.py"),
    }
    manifest = {
        "manifest_schema_version": 1,
        "campaign_id": "m3-current-source-sequential-faults",
        "evidence_class": "compiled host C-engine simulation; not physical measurement",
        "git_commit": os.environ.get("GITHUB_SHA"),
        "git_ref": os.environ.get("GITHUB_REF_NAME"),
        "seed_base": a.seed,
        "trials_per_k": a.trials,
        "max_faults": a.max_faults,
        "total_trials": len(rows),
        "architectures": list(M2.MODES.values()),
        "seed_rule": "seed = base + k*100000 + trial_index (same seed and bit/word schedule across architectures)",
        "fault_model": "one stuck-opposite-reference bit injected into the currently active block for task 0 before each engine tick",
        "library_path": os.path.relpath(M2.LIB, ROOT),
        "library_sha256": hashlib.sha256(M2.LIB.read_bytes()).hexdigest(),
        "source_sha256": source_hashes,
        "harness_sha256": harness_hashes,
        "raw_trials_sha256": hashlib.sha256((out / "raw_trials.csv").read_bytes()).hexdigest(),
        "python": platform.python_version(),
        "platform": platform.platform(),
        "summary": summary,
    }
    (out / "summary.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {out / 'raw_trials.csv'} ({len(rows)} runs), summary.json and provenance hashes")


if __name__ == "__main__":
    main()