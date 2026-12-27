# AegisMem — Verified Experimental Results Summary (Simulated)

> **Auto-generated directly from executed C99 engine runs** (`c_core/libaegismem.so` via `experiments/run_experiments.py`) on 2026-12-27 07:03 UTC.
> **Important Distinction:** All metrics below are **simulated** using the compiled zero-heap C99 AegisMem engine with datasheet-grounded timing constants (STM32L432KC, MB85RS64V FRAM, W25Q16JV NOR Flash). Physical bench power and SPI oscilloscope measurements require hardware assembly (see hardware/hardware-architecture.md).

## 1. Static Footprint & Bandwidth (Exact sizeof from Compiled C99 Binary)

| Metric | Exact Measured Value | Notes |
| :--- | :--- | :--- |
| `sizeof(aegis_fault_map_t)` | **112 bytes** | Single Fault Map + Relocation Table + CRC32C |
| TMR FRAM Journal (3 copies) | **336 bytes** | **4.10%** of 64-Kbit (8,192 B) MB85RS64V FRAM |
| Compact Binary Delta-Telemetry Packet | **20 bytes** | Includes 4-byte CRC32C; well under 32-byte slow-link target |
| Heap Allocation (malloc/free) | **0 bytes** | 100% static bounded memory allocation |

## 2. Cascading Permanent Stuck-At Faults (100 Monte Carlo Trials per Level)

| Permanent Faults | Standard Watchdog Survival | Static Dual-Bank A/B Survival | **AegisMem Survival** | AegisMem Mean Uptime | AegisMem Golden-Core Entries |
| :---: | :---: | :---: | :---: | :---: | :---: |
| 1 | 86.0% | 100.0% | **100.0%** | 100.0% | 0.0% |
| 2 | 79.0% | 98.0% | **100.0%** | 100.0% | 0.0% |
| 3 | 61.0% | 93.0% | **100.0%** | 100.0% | 0.0% |
| 5 | 38.0% | 74.0% | **100.0%** | 100.0% | 0.0% |
| 8 | 16.0% | 50.0% | **100.0%** | 100.0% | 0.0% |
| 10 | 7.0% | 26.0% | **100.0%** | 100.0% | 0.0% |
| 12 | 0.0% | 9.0% | **100.0%** | 100.0% | 0.0% |

![Survival vs Faults](plots/survival_vs_faults.png)

## 3. Simulated Detection & Recovery Latency by Fault Class

| Fault Class | Samples | Mean Detection (ms) | Mean Recovery (ms) | Max Recovery (ms) |
| :--- | :---: | :---: | :---: | :---: |
| Single-bit SEU (SECDED) | 50 | 0.269 | 45.580 | 45.580 |
| Multi-bit Transient SEU | 50 | 0.208 | 137.540 | 137.540 |
| 1-Block Permanent Stuck-At | 50 | 0.242 | 92.680 | 92.680 |
| Permanent + 2 Bad Spares | 50 | 0.242 | 184.560 | 184.560 |
| Exhaustion -> Golden Core | 30 | 0.182 | 47.100 | 47.100 |

![Recovery Latency](plots/recovery_latency_dist.png)

## 4. Power-Loss Anti-Bricking, TMR Metadata & Wear-Out Stress

| Stress Test | Trials | Integrity / Survival Rate | Brick / Unrecoverable Rate | Mean FRAM Auto-Heals / Isolated |
| :--- | :---: | :---: | :---: | :---: |
| Power-Loss Torn Write (ops 1..15) | 300 | **100.0%** | 0.0% | 0.53 |
| TMR FRAM Corrupt (0/3 slots) | 100 | **100.0%** | 0.0% | 0.00 |
| TMR FRAM Corrupt (1/3 slots) | 100 | **100.0%** | 0.0% | 1.00 |
| TMR FRAM Corrupt (2/3 slots) | 100 | **100.0%** | 0.0% | 2.00 |
| TMR FRAM Corrupt (3/3 slots) | 100 | **0.0%** | 100.0% | 0.00 |
| NOR Wear-Out Stress (8-cycle limit) | 50 | **100.0%** | 0.0% | 1.00 |

![Power Loss Integrity](plots/power_loss_integrity.png)

![Memory and Telemetry Overhead](plots/memory_and_telemetry_overhead.png)

## Raw Data Files
- results/data/cascading_faults_sweep.csv
- results/data/recovery_latency_breakdown.csv
- results/data/power_loss_and_tmr_stress.csv
- results/data/experiment_summary.json
- results/logs/experiment_run.log
