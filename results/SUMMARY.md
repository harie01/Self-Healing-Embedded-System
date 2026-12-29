# AegisMem — Experimental Results Summary (Simulated)

> **Auto-generated from the compiled C99 reference engine** (libaegismem.dll) via experiments/run_experiments.py on 2026-12-28 04:16 UTC.
> **Evidence boundary:** These are host-model simulations and model-derived storage sizes. They are not MCU timing, physical power, measured endurance or hardware reliability results. The watchdog and dual-bank curves are simplified software baselines, not measurements of commercial products.

## 1. Static Footprint & Bandwidth (Exact sizeof from Compiled C99 Binary)

| Metric | Exact Measured Value | Notes |
| :--- | :--- | :--- |
| Host engine structure size | **20136 bytes** | Simulator build only; not MCU RAM usage |
| Host fault-map structure size | **112 bytes** | In-memory map; not serialized FRAM record size |
| Host-model journal slots | **672 bytes** | Six in-memory structures in the host model |
| Target FRAM journal wire format | **768 bytes** | Six 128-byte records; **9.38%** of 8-KiB FRAM |
| Compact binary telemetry packet | **20 bytes** | Includes 4-byte CRC32C; target design limit is 32 bytes |
| Target heap policy | **0 bytes allocated** | ELF checker rejects heap allocation and POSIX syscall symbols |

## 2. Cascading Permanent Stuck-At Faults (100 Monte Carlo Trials per Level)

| Permanent Faults | Standard Watchdog Survival | Static Dual-Bank A/B Survival | **AegisMem Survival** | AegisMem Mean Uptime | AegisMem Golden-Core Entries |
| :---: | :---: | :---: | :---: | :---: | :---: |
| 1 | 86.0% | 100.0% | **100.0%** | 100.0% | 0.0% |
| 2 | 79.0% | 98.0% | **99.0%** | 99.4% | 0.0% |
| 3 | 61.0% | 93.0% | **97.0%** | 98.4% | 0.0% |
| 5 | 38.0% | 74.0% | **85.0%** | 92.6% | 0.0% |
| 8 | 16.0% | 50.0% | **71.0%** | 86.6% | 0.0% |
| 10 | 7.0% | 26.0% | **49.0%** | 77.1% | 0.0% |
| 12 | 0.0% | 9.0% | **19.0%** | 65.6% | 4.0% |

![Survival vs Faults](plots/survival_vs_faults.png)

## 3. Simulated Detection & Recovery Latency by Fault Class

| Fault Class | Samples | Mean Detection (ms) | Mean Recovery (ms) | Max Recovery (ms) |
| :--- | :---: | :---: | :---: | :---: |
| Single-bit SEU (SECDED) | 50 | 0.269 | 48.460 | 48.460 |
| Multi-bit Transient SEU | 50 | 0.208 | 48.460 | 48.460 |
| 1-Block Permanent Stuck-At | 50 | 0.242 | 48.460 | 48.460 |
| Permanent + 2 Bad Spares | 50 | 0.242 | 142.140 | 142.140 |
| Exhaustion -> Golden Core | 30 | 0.182 | 0.000 | 0.000 |

![Recovery Latency](plots/recovery_latency_dist.png)

## 4. Power-Loss Anti-Bricking, TMR Metadata & Wear-Out Stress

| Stress Test | Trials | Integrity / Survival Rate | Brick / Unrecoverable Rate | Mean Blocks Isolated (wear test) |
| :--- | :---: | :---: | :---: | :---: |
| Power-Loss Torn Write (ops 1..15) | 300 | **100.0%** | 0.0% | — |
| TMR FRAM Replica Corruption (0/3 replicas) | 100 | **100.0%** | 0.0% | — |
| TMR FRAM Replica Corruption (1/3 replicas) | 100 | **100.0%** | 0.0% | — |
| TMR FRAM Replica Corruption (2/3 replicas) | 100 | **0.0%** | 100.0% | — |
| TMR FRAM Replica Corruption (3/3 replicas) | 100 | **0.0%** | 100.0% | — |
| NOR Wear-Out Stress (8-cycle limit) | 50 | **100.0%** | 0.0% | 10.00 |

![Power Loss Integrity](plots/power_loss_integrity.png)

![Memory and Telemetry Overhead](plots/memory_and_telemetry_overhead.png)

## Raw Data Files
- results/data/cascading_faults_sweep.csv
- results/data/recovery_latency_breakdown.csv
- results/data/power_loss_and_tmr_stress.csv
- results/data/experiment_summary.json
- results/logs/experiment_run.log
