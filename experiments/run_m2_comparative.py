#!/usr/bin/env python3
"""M2 comparative fault campaign: watchdog_only vs dual_bank vs aegismem.

Reconstructed from the archived Python 3.12 bytecode of the original harness
(experiments/__pycache__/run_m2_comparative.cpython-312.pyc, 28 Dec 2026).
The reconstruction is accepted only if it regenerates the archived datasets
row for row (see experiments/verify_m2_reproduction.py and
docs/benchmark-recovery.md).

Evidence class: compiled host C-engine simulation. Latencies are model-derived,
not MCU measurements. Do not quote these results as field reliability.

Trial seeds: seed = base + scenario_index * 100000 + trial_index. The same seed
is used for all three architectures of a trial, so comparisons are paired.

Usage (after experiments/build_library.py):
    python experiments/run_m2_comparative.py --trials 100 --seed 20261229
    python experiments/run_m2_comparative.py --trials 50 --seed 20261228 --out results/m2/campaign_900
"""
from __future__ import annotations

import argparse
import csv
import ctypes
import hashlib
import json
import os
import platform
import random
import statistics
from collections import defaultdict
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_LIB = ROOT / "c_core" / ("libaegismem.dll" if os.name == "nt" else "libaegismem.so")
LIB = Path(os.environ["AEGIS_LIB"]) if os.environ.get("AEGIS_LIB") else DEFAULT_LIB
OUT = ROOT / "results" / "m2"
ENGINE_SRC = ROOT / "c_core" / "src" / "aegismem_engine.c"

SCENARIOS = (
    "single_bit_transient",
    "double_bit_transient",
    "permanent_stuck_at",
    "bad_first_spare",
    "two_critical_blocks",
    "active_and_backup_corrupt",
)
MODES = {0: "watchdog_only", 1: "dual_bank", 2: "aegismem"}
U64_MASK = 0xFFFFFFFFFFFFFFFF

INTERPRETATION_RULES = [
    "## Interpretation rules",
    "",
    "- Recovery success requires live telemetry and every targeted active task block to decode exactly to the factory reference image with the expected stored CRC.",
    "- Fail-closed requires telemetry unavailable and target data not verified.",
    "- Silent corruption means telemetry remains alive while target data fails reference verification.",
    "- active_and_backup_corrupt is deliberately unrecoverable; the correct result is fail-closed, not recovery.",
    "- Erase delta counts modeled sector erases; it is not byte-write, energy or endurance measurement.",
    "- Watchdog-only and dual-bank are software baselines in this same C engine, not commercial product measurements."
]

RAW_FIELDS = [
    "scenario", "mode_id", "architecture", "seed", "init_rc", "tick_rc", "sys_state",
    "telemetry_alive", "active_blocks", "verified_tasks", "all_target_data_valid",
    "successful_recovery", "fail_closed", "silent_corruption", "recoverable_scenario",
    "last_detect_us", "last_recover_us", "detect_events", "recover_events",
    "relocations_succeeded", "bad_spares_rejected", "blocks_isolated", "journal_commits",
    "secded_single_corrections", "secded_double_detections", "erase_count_delta",
    "simulated_elapsed_us", "injection_word", "injection_bit_mask",
]


class Metrics(ctypes.Structure):
    """Mirror of aegis_metrics_t in c_core (field order must match the C header)."""

    _fields_ = [
        ("total_ticks", ctypes.c_uint32),
        ("telemetry_ok_ticks", ctypes.c_uint32),
        ("crash_loops", ctypes.c_uint32),
        ("secded_single_corrections", ctypes.c_uint32),
        ("secded_double_detections", ctypes.c_uint32),
        ("crc_mismatches", ctypes.c_uint32),
        ("transient_repairs", ctypes.c_uint32),
        ("permanent_blocks_isolated", ctypes.c_uint32),
        ("relocations_succeeded", ctypes.c_uint32),
        ("relocations_failed_bad_spare", ctypes.c_uint32),
        ("tasks_shed", ctypes.c_uint32),
        ("golden_core_entries", ctypes.c_uint32),
        ("journal_commits", ctypes.c_uint32),
        ("journal_auto_heals", ctypes.c_uint32),
        ("power_cuts_survived", ctypes.c_uint32),
        ("brick_events", ctypes.c_uint32),
        ("total_detect_time_us", ctypes.c_uint64),
        ("total_recover_time_us", ctypes.c_uint64),
        ("last_detect_time_us", ctypes.c_uint64),
        ("last_recover_time_us", ctypes.c_uint64),
        ("detect_events", ctypes.c_uint32),
        ("recover_events", ctypes.c_uint32),
    ]


# aegis_metrics_t: 16 x uint32_t, 4 x uint64_t, 2 x uint32_t.
# Keep this guard aligned with c_core/include/aegismem_types.h.
if ctypes.sizeof(Metrics) != 104:
    raise RuntimeError(
        f"ctypes Metrics ABI mismatch: expected 104 bytes, got {ctypes.sizeof(Metrics)}"
    )


def bind():
    """Load the FFI library and declare every signature the harness uses."""
    if not LIB.exists():
        raise FileNotFoundError("Missing C shared library; run python experiments/build_library.py")
    x = ctypes.CDLL(str(LIB))
    x.aegis_ffi_init.argtypes = [ctypes.c_int, ctypes.c_uint32]
    x.aegis_ffi_init.restype = ctypes.c_int
    x.aegis_ffi_tick.restype = ctypes.c_int
    x.aegis_ffi_inject_stuck.argtypes = [ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint64, ctypes.c_uint64]
    x.aegis_ffi_inject_stuck.restype = ctypes.c_int
    x.aegis_ffi_inject_transient.argtypes = [ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint64, ctypes.c_uint8]
    x.aegis_ffi_inject_transient.restype = ctypes.c_int
    x.aegis_ffi_get_sys_state.restype = ctypes.c_int
    x.aegis_ffi_is_telemetry_alive.restype = ctypes.c_int
    for name in ("aegis_ffi_get_task_active_block", "aegis_ffi_get_task_mode"):
        fn = getattr(x, name)
        fn.argtypes = [ctypes.c_uint8]
        fn.restype = ctypes.c_uint8
    x.aegis_ffi_get_task_reference_word.argtypes = [ctypes.c_uint8, ctypes.c_uint8]
    x.aegis_ffi_get_task_reference_word.restype = ctypes.c_uint64
    x.aegis_ffi_verify_task_block.argtypes = [ctypes.c_uint8, ctypes.c_uint8]
    x.aegis_ffi_verify_task_block.restype = ctypes.c_int
    x.aegis_ffi_get_block_erase_count.argtypes = [ctypes.c_uint8]
    x.aegis_ffi_get_block_erase_count.restype = ctypes.c_uint32
    x.aegis_ffi_get_sim_time_us.restype = ctypes.c_uint64
    x.aegis_ffi_get_metrics.argtypes = [ctypes.POINTER(Metrics)]
    x.aegis_ffi_get_metrics.restype = None
    return x


def metrics(lib):
    m = Metrics()
    lib.aegis_ffi_get_metrics(ctypes.byref(m))
    return m


def erases(lib):
    """Total modelled sector erases across the 16 logical blocks."""
    return sum(int(lib.aegis_ffi_get_block_erase_count(i)) for i in range(16))


def force_stuck_opposite_reference(lib, task, block, word, bit):
    """Stick one bit of a block word opposite to the factory reference value."""
    reference = int(lib.aegis_ffi_get_task_reference_word(task, word))
    if reference & bit:
        lib.aegis_ffi_inject_stuck(block, word, bit, 0)
    else:
        lib.aegis_ffi_inject_stuck(block, word, 0, bit)


def inject(lib, scenario, rng):
    """Apply the scenario's fault. Returns (word, bit) for the raw record."""
    word = rng.randrange(32)
    bit = 1 << rng.randrange(64)
    if scenario == "single_bit_transient":
        lib.aegis_ffi_inject_transient(1, word, bit, 0)
    elif scenario == "double_bit_transient":
        bit2 = 1 << ((bit.bit_length() + 10) % 64)
        lib.aegis_ffi_inject_transient(1, word, bit | bit2, 0)
    elif scenario == "permanent_stuck_at":
        force_stuck_opposite_reference(lib, 0, 1, word, bit)
    elif scenario == "bad_first_spare":
        ref = int(lib.aegis_ffi_get_task_reference_word(0, 0))
        lib.aegis_ffi_inject_stuck(9, 0, ref, (~ref) & U64_MASK)
        force_stuck_opposite_reference(lib, 0, 1, word, bit)
    elif scenario == "two_critical_blocks":
        force_stuck_opposite_reference(lib, 0, 1, word, bit)
        force_stuck_opposite_reference(lib, 1, 2, (word + 7) % 32, bit)
    elif scenario == "active_and_backup_corrupt":
        # Deterministic double-bit XOR in the active block (1) and the backup block (5).
        # Reproduces all 100 archived aegismem records exactly. The stuck-at variant that
        # the bytecode appears to call reproduces only ~21% of them (see docs/benchmark-recovery.md).
        bit2 = 1 << ((bit.bit_length() + 10) % 64)
        double_mask = bit | bit2
        lib.aegis_ffi_inject_transient(1, word, double_mask, 0)
        lib.aegis_ffi_inject_transient(5, (word + 3) % 32, double_mask, 0)
    else:
        raise ValueError(scenario)
    return word, bit


def trial(lib, scenario, mode, seed):
    rng = random.Random(seed)
    init_rc = int(lib.aegis_ffi_init(mode, 100000))
    if init_rc:
        raise RuntimeError(f"factory init failed: {init_rc}")
    word, bit = inject(lib, scenario, rng)
    erase0 = erases(lib)
    time0 = int(lib.aegis_ffi_get_sim_time_us())
    tick_rc = int(lib.aegis_ffi_tick())
    elapsed = int(lib.aegis_ffi_get_sim_time_us()) - time0
    m = metrics(lib)
    tasks = (0, 1) if scenario == "two_critical_blocks" else (0,)
    active = {str(t): int(lib.aegis_ffi_get_task_active_block(t)) for t in tasks}
    verified = {str(t): bool(lib.aegis_ffi_verify_task_block(t, active[str(t)])) for t in tasks}
    alive = bool(lib.aegis_ffi_is_telemetry_alive())
    data_ok = all(verified.values())
    return {
        "scenario": scenario,
        "mode_id": mode,
        "architecture": MODES[mode],
        "seed": seed,
        "init_rc": init_rc,
        "tick_rc": tick_rc,
        "sys_state": int(lib.aegis_ffi_get_sys_state()),
        "telemetry_alive": int(alive),
        "active_blocks": json.dumps(active, sort_keys=True),
        "verified_tasks": json.dumps(verified, sort_keys=True),
        "all_target_data_valid": int(data_ok),
        "successful_recovery": int(alive and data_ok),
        "fail_closed": int(not alive),
        "silent_corruption": int(alive and not data_ok),
        "recoverable_scenario": int(scenario != "active_and_backup_corrupt"),
        "last_detect_us": int(m.last_detect_time_us),
        "last_recover_us": int(m.last_recover_time_us),
        "detect_events": int(m.detect_events),
        "recover_events": int(m.recover_events),
        "relocations_succeeded": int(m.relocations_succeeded),
        "bad_spares_rejected": int(m.relocations_failed_bad_spare),
        "blocks_isolated": int(m.permanent_blocks_isolated),
        "journal_commits": int(m.journal_commits),
        "secded_single_corrections": int(m.secded_single_corrections),
        "secded_double_detections": int(m.secded_double_detections),
        "erase_count_delta": erases(lib) - erase0,
        "simulated_elapsed_us": elapsed,
        "injection_word": word,
        "injection_bit_mask": f"0x{bit:016x}",
    }


def pct(values, q):
    """Nearest-rank percentile, as in the original harness (Python round)."""
    if not values:
        return None
    values = sorted(values)
    return values[round((len(values) - 1) * q)]


def summarize(rows):
    groups = defaultdict(list)
    for r in rows:
        groups[(r["scenario"], r["architecture"])].append(r)
    out = []
    for (scenario, arch), rs in sorted(groups.items()):
        n = len(rs)
        latencies = [r["last_recover_us"] for r in rs if r["successful_recovery"]]
        out.append({
            "scenario": scenario,
            "architecture": arch,
            "trials": n,
            "recovery_success_pct": round(100.0 * sum(r["successful_recovery"] for r in rs) / n, 4),
            "fail_closed_pct": round(100.0 * sum(r["fail_closed"] for r in rs) / n, 4),
            "data_verified_pct": round(100.0 * sum(r["all_target_data_valid"] for r in rs) / n, 4),
            "telemetry_alive_pct": round(100.0 * sum(r["telemetry_alive"] for r in rs) / n, 4),
            "silent_corruption_count": sum(r["silent_corruption"] for r in rs),
            "latency_samples": len(latencies),
            "latency_p50_us": pct(latencies, 0.5),
            "latency_p95_us": pct(latencies, 0.95),
            "latency_max_us": max(latencies) if latencies else None,
            "mean_erase_count_delta": round(statistics.mean(r["erase_count_delta"] for r in rs), 4),
            "mean_journal_commits": round(statistics.mean(r["journal_commits"] for r in rs), 4),
            "mean_relocations": round(statistics.mean(r["relocations_succeeded"] for r in rs), 4),
            "mean_bad_spares_rejected": round(statistics.mean(r["bad_spares_rejected"] for r in rs), 4),
        })
    return out


def write_report(out_dir, manifest, summary, rows):
    lines = [
        "# M2 Comparative Fault Campaign", "",
        f"- Generated UTC: {manifest['generated_utc']}",
        f"- Runs: {len(rows)} ({manifest['trials_per_scenario_per_architecture']} per scenario per architecture)",
        f"- Seed base: {manifest['base_seed']}; each scenario seed is reused across all three modes.",
        "- Evidence boundary: compiled host C-engine simulation. Latencies are model-derived, not MCU measurements.",
        f"- Engine source SHA-256: {manifest['engine_source_sha256']}", "",
        "| Scenario | Architecture | Recovery success | Fail-closed | Data verified | Silent corruption | p50 us | p95 us | Max us | Mean erase delta | Journal commits |",
        "|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|",
    ]
    na = lambda v, f="{}": "n/a" if v is None else f.format(v)
    for s in summary:
        lines.append(
            f"| {s['scenario']} | {s['architecture']} | {s['recovery_success_pct']:.1f}% | "
            f"{s['fail_closed_pct']:.1f}% | {s['data_verified_pct']:.1f}% | {s['silent_corruption_count']} | "
            f"{na(s['latency_p50_us'])} | {na(s['latency_p95_us'])} | {na(s['latency_max_us'])} | "
            f"{s['mean_erase_count_delta']:.2f} | {s['mean_journal_commits']:.2f} |"
        )
    lines += [""] + INTERPRETATION_RULES + ["", "## Artifacts", "",
              "- raw_trials.csv: one row per trial and architecture.",
              "- summary.json: metrics, seed schedule, source/library hashes and environment.", ""]
    (out_dir / "REPORT.md").write_text("\n".join(lines), encoding="utf-8")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--trials", type=int, default=50)
    ap.add_argument("--seed", type=int, default=20261228)
    ap.add_argument("--out", type=Path, default=OUT, help="output directory (default results/m2)")
    a = ap.parse_args()
    if not (1 <= a.trials <= 10000):
        ap.error("--trials must be 1..10000")

    lib = bind()
    out_dir = a.out if a.out.is_absolute() else ROOT / a.out
    out_dir.mkdir(parents=True, exist_ok=True)

    rows = []
    for si, scenario in enumerate(SCENARIOS):
        for ti in range(a.trials):
            seed = a.seed + si * 100000 + ti
            for mode in MODES:
                rows.append(trial(lib, scenario, mode, seed))

    with (out_dir / "raw_trials.csv").open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=RAW_FIELDS)
        w.writeheader()
        w.writerows(rows)

    summary = summarize(rows)
    manifest = {
        "generated_utc": datetime.now(timezone.utc).isoformat(),
        "evidence_class": "compiled host C-engine simulation; not physical measurement",
        "trials_per_scenario_per_architecture": a.trials,
        "total_trials": len(rows),
        "base_seed": a.seed,
        "same_seed_schedule_across_architectures": True,
        "scenarios": list(SCENARIOS),
        "architectures": {str(k): v for k, v in MODES.items()},
        "engine_source_sha256": hashlib.sha256(ENGINE_SRC.read_bytes()).hexdigest(),
        "library_sha256": hashlib.sha256(LIB.read_bytes()).hexdigest(),
        "python": platform.python_version(),
        "platform": platform.platform(),
        "summary": summary,
    }
    (out_dir / "summary.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    write_report(out_dir, manifest, summary, rows)
    silent = sum(r["silent_corruption"] for r in rows)
    print(f"Completed {len(rows)} runs; silent corruption observations={silent}")
    print(f"Report: {out_dir / 'REPORT.md'}")


if __name__ == "__main__":
    main()
