# AegisMem — Final Competition Evidence Report & Presentation Outline

**Competition:** Design Hacks — Beyond the Blueprint (Round 1 & Technical Defense)  
**Track:** EC-02 — Self-Healing Embedded Systems When Memory Hardware Fails Permanently  
**Team:** The Maniacs | Panimalar Engineering College, ECE

---

## 1. End-to-End Evidence Chain

> **Real Failure Evidence** (Voyager 1 FDS 2023–2024; Opportunity Flash Bank 7 2014–2015)  
> -> **Research Gap** (Watchdogs crash-loop; static A/B dies on 2nd fault; rad-hard TMR exceeds 2 W & COTS budget)  
> -> **Original Architecture** (**AegisMem**: Zero-Heap C99 SECDED + CRC32C + Stuck-At Probe + TMR FRAM Journal + Atomic Relocation + Golden Core)  
> -> **Working Software** (Compiled C99 `libaegismem.so`, `-Wall -Wextra -Werror -pedantic`, ASan/UBSan clean, 91.14% gcov line coverage)  
> -> **Reproducible Experiments** (3,600+ seeded Monte Carlo & stress runs in `experiments/run_experiments.py`)  
> -> **Hardware Feasibility** (STM32L432KC + MB85RS64V + W25Q16JV + TPS3823; ~0.28 W peak datasheet budget; ~₹2,460 BOM)  
> -> **Verified Results** (`results/SUMMARY.md`, CSV/JSON datasets, 4 plots)

---

## 2. Verified Key Metrics (Simulated via Compiled C99 Engine)

*All metrics below were generated directly by executing `./build.sh` and `python3 experiments/run_experiments.py`. Physical hardware bench measurements are explicitly separated as Round 2 work.*

| Metric | Standard Watchdog | Static Dual-Bank A/B | **AegisMem (Ours)** | Evidence Artifact |
| :--- | :---: | :---: | :---: | :--- |
| **Survival @ 5 Permanent Faults** (100 trials) | 38.0% | 74.0% | **100.0%** | `results/data/cascading_faults_sweep.csv` |
| **Survival @ 10 Permanent Faults** (100 trials) | 7.0% | 26.0% | **100.0%** | `results/data/cascading_faults_sweep.csv` |
| **Survival @ 12 Permanent Faults** (100 trials) | 0.0% | 9.0% | **100.0%** | `results/data/cascading_faults_sweep.csv` |
| **Power-Loss Torn-Write Anti-Bricking** (300 trials) | N/A | N/A | **100.0% (0 bricks)** | `results/data/power_loss_and_tmr_stress.csv` |
| **TMR FRAM 1/3 & 2/3 Slot Corruption Recovery** | N/A | N/A | **100.0% auto-healed** | `results/data/power_loss_and_tmr_stress.csv` |
| **1-Block Permanent Fault Sim. Recovery Time** | Infinite crash loop | ~0.2 ms (1st fault only) | **92.68 ms** (incl. 45 ms NOR erase) | `results/data/recovery_latency_breakdown.csv` |
| **TMR FRAM Footprint / Telemetry Packet** | — | — | **336 B (4.1% FRAM) / 20 B pkt** | `results/data/experiment_summary.json` |
| **C99 Core Tests + ASan/UBSan + Coverage** | — | — | **15/15 Pass, 0 Sanitizer Errors, 91.14% Line Cov.** | `./build.sh` |
| **Datasheet Peak Power Budget** | — | — | **~0.276 W** (>7x margin under 2.0 W) | `hardware/hardware-architecture.md` |

---

## 3. Recommended 8-Slide Judge Pitch Outline

1. **Slide 1 — Title & Hook:** *AegisMem: Autonomous Self-Healing Memory for <= 2 W COTS Embedded Systems* (Team The Maniacs, PEC ECE).
2. **Slide 2 — The Real-World Problem:** Voyager 1's 5-month blackout from 3% permanent memory loss & Opportunity's Bank 7 wear-out—and why watchdogs just crash-loop.
3. **Slide 3 — The Engineering Gap:** Comparison matrix showing why AegisMem fills the gap between fragile A/B bootloaders and $100k rad-hard TMR hardware.
4. **Slide 4 — AegisMem Architecture:** Layered diagram (Hamming(72,64) SECDED + CRC32C, `0xAA/0x55` probe, 3-copy TMR FRAM Journal, Atomic Write-Verify-Switch, Golden Core).
5. **Slide 5 — Hardware Feasibility (<= 2 W):** `hardware/schematic.svg`, STM32L432KC + MB85RS64V + W25Q16JV + TPS3823, ~0.276 W peak power budget, ~₹2,460 BOM.
6. **Slide 6 — Verified Experimental Evidence:** Embed `results/plots/survival_vs_faults.png` & `results/plots/power_loss_integrity.png` (100% survival vs 0% Watchdog / 9% Dual-Bank at 12 faults; 0% bricking across 300 power cuts).
7. **Slide 7 — Latency & Overhead:** Embed `results/plots/recovery_latency_dist.png` & `results/plots/memory_and_telemetry_overhead.png` (92.7 ms recovery, 336 B FRAM, 20 B telemetry packet).
8. **Slide 8 — Software Rigor, Limitations & Round 2 Hardware Plan:** Zero-heap C99, ASan/UBSan, 91.14% gcov coverage, honest limitations, and concrete STM32 Nucleo bench validation plan.
