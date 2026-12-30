# AegisMem — Experimental Results Summary (Simulated)

> **Auto-generated from the compiled C99 reference engine** (libaegismem.dll) via experiments/run_experiments.py on 2026-12-30 01:49 UTC.
> **Evidence boundary:** These are host-model simulations and model-derived storage sizes. They are not MCU timing, physical power, measured endurance or hardware reliability results. The watchdog and dual-bank curves are simplified software baselines, not measurements of commercial products.

## 1. Static Footprint & Bandwidth (Exact sizeof from Compiled C99 Binary)

| Metric | Exact Measured Value | Notes |
| :--- | :--- | :--- |
| Host engine structure size | **20872 bytes** | Simulator build only; not MCU RAM usage |
| Host fault-map structure size | **176 bytes** | In-memory map; not serialized FRAM record size |
| Host-model journal slots | **1056 bytes** | Six in-memory structures in the host model |
| Target FRAM journal wire format | **1152 bytes** | Six 192-byte records; **14.06%** of 8-KiB FRAM |
| Compact binary telemetry packet | **20 bytes** | Includes 4-byte CRC32C; target design limit is 32 bytes |
| Target heap policy | **0 bytes allocated** | ELF checker rejects heap allocation and POSIX syscall symbols |

## 2. Cascading Permanent Stuck-At Faults (100 Monte Carlo Trials per Level)

| Permanent Faults | Standard Watchdog Survival | Static Dual-Bank A/B Survival | **AegisMem Survival** | AegisMem Mean Uptime | AegisMem Golden-Core Entries |
| :---: | :---: | :---: | :---: | :---: | :---: |
| 1 | 86.0% | 100.0% | **100.0%** | 100.0% | 0.0% |
| 2 | 79.0% | 98.0% | **100.0%** | 99.9% | 0.0% |
| 3 | 61.0% | 93.0% | **100.0%** | 99.6% | 0.0% |
| 5 | 38.0% | 74.0% | **100.0%** | 98.5% | 0.0% |
| 8 | 16.0% | 50.0% | **100.0%** | 97.3% | 0.0% |
| 10 | 7.0% | 26.0% | **100.0%** | 95.9% | 0.0% |
| 12 | 0.0% | 9.0% | **100.0%** | 93.8% | 0.0% |

![Survival vs Faults](plots/survival_vs_faults.png)

## 3. Simulated Detection & Recovery Latency by Fault Class

| Fault Class | Samples | Mean Detection (ms) | Mean Recovery (ms) | Max Recovery (ms) |
| :--- | :---: | :---: | :---: | :---: |
| Single-bit SEU (SECDED) | 50 | 1.289 | 0.000 | 0.000 |
| Multi-bit Transient SEU | 50 | 1.228 | 24.364 | 24.364 |
| 1-Block Permanent Stuck-At | 50 | 1.262 | 24.364 | 24.364 |
| Permanent + 2 Bad Spares | 50 | 1.262 | 0.000 | 0.000 |
| Exhaustion -> Golden Core | 30 | 1.202 | 0.000 | 0.000 |

![Recovery Latency](plots/recovery_latency_dist.png)

## 4. Power-Loss Anti-Bricking, TMR Metadata & Wear-Out Stress

| Stress Test | Trials | Integrity / Survival Rate | Brick / Unrecoverable Rate | Mean Blocks Isolated (wear test) |
| :--- | :---: | :---: | :---: | :---: |
| Power-Loss Torn Write (ops 1..15) | 300 | **100.0%** | 0.0% | — |
| TMR FRAM Replica Corruption (0/3 replicas) | 100 | **100.0%** | 0.0% | — |
| TMR FRAM Replica Corruption (1/3 replicas) | 100 | **100.0%** | 0.0% | — |
| TMR FRAM Replica Corruption (2/3 replicas) | 100 | **0.0%** | 100.0% | — |
| TMR FRAM Replica Corruption (3/3 replicas) | 100 | **0.0%** | 100.0% | — |
| Repeated transient-correction threshold (12 injected events; not a physical wear-out test) | 50 | **100.0%** | 0.0% | 0.00 |

![Power Loss Integrity](plots/power_loss_integrity.png)

![Memory and Telemetry Overhead](plots/memory_and_telemetry_overhead.png)

## Raw Data Files
- results/data/cascading_faults_sweep.csv
- results/data/recovery_latency_breakdown.csv
- results/data/power_loss_and_tmr_stress.csv
- results/data/experiment_summary.json
- results/logs/experiment_run.log
