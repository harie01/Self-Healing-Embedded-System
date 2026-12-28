# AegisMem — Self-Healing Embedded Systems When Memory Hardware Fails Permanently

**Competition:** Design Hacks 2026 — Beyond the Blueprint | **Track:** ECE (Problem Statement **EC-02**)  
**Team:** **The Maniacs** — Panimalar Engineering College, Department of ECE  

[![CI](https://github.com/harie01/Self-Healing-Embedded-System/actions/workflows/ci.yml/badge.svg)](https://github.com/harie01/Self-Healing-Embedded-System/actions/workflows/ci.yml)

**AegisMem** is an original, zero-heap (`malloc`-free), deterministic C99 self-healing memory architecture designed for low-power (<= 2 W) COTS embedded systems that must survive **permanent stuck-at memory hardware failures** without human intervention—inspired by NASA's Voyager 1 FDS memory failure (2023–2024) and Mars Rover Opportunity's flash bank wear-out (2014–2015).

---

## Key Innovations

1. **Dual-Tier Integrity:** Real **Hamming(72,64) SECDED** (corrects 1-bit transient SEUs on the fly, detects 2-bit errors) + **CRC32C (Castagnoli)** block checksums.
2. **Active Fault Discrimination:** Complementary `0xAA/0x55` stuck-at probing separates transient radiation glitches from permanently dead silicon so spare blocks are never wasted.
3. **TMR Versioned FRAM Fault-Map Journal:** 3 redundant copies (**336 bytes** total = 4.1% of an 8 KB MB85RS64V SPI FRAM with $10^{12}$ write endurance) with sequential atomic commits and boot-time auto-healing—eliminating torn-write bricking.
4. **Atomic Write-Verify-Switch Relocation:** Candidate spare blocks in W25Q16JV SPI NOR Flash are written and verified word-for-word *before* switching; secretly dead spares are rejected and blacklisted.
5. **Graceful Task Shedding & Immutable Golden Core:** Priority-weighted shedding (`CRITICAL > IMPORTANT > OPTIONAL`) reclaims healthy blocks before falling back deterministically to a write-protected Block 0 Golden Core emitting **20-byte binary delta-telemetry**.

---

## Verified Experimental Results (Simulated via Compiled C99 Engine)

> **Distinction:** All results below were produced by running the actual compiled C99 core (`c_core/libaegismem.so`) through `experiments/run_experiments.py`. Physical hardware power/SPI bench validation is documented for Round 2 in `hardware/hardware-architecture.md`.

| Metric | Standard Watchdog | Static Dual-Bank A/B | **AegisMem (Ours)** |
| :--- | :---: | :---: | :---: |
| **Telemetry Survival @ 5 Permanent Faults** (100 trials) | 38.0% | 74.0% | **100.0%** |
| **Telemetry Survival @ 10 Permanent Faults** (100 trials) | 7.0% | 26.0% | **100.0%** |
| **Telemetry Survival @ 12 Permanent Faults** (100 trials) | 0.0% | 9.0% | **100.0%** |
| **Power-Loss Torn-Write Integrity** (300 trials) | N/A | N/A | **100.0% (0% bricking)** |
| **TMR FRAM Resilience (1/3 & 2/3 slots corrupt)** | N/A | N/A | **100.0% auto-healed** |
| **1-Block Permanent Recovery Time (datasheet-timed sim.)** | Infinite crash loop | ~0.2 ms (1st only) | **92.68 ms** |
| **Telemetry Packet / TMR FRAM Footprint** | — | — | **20 B / 336 B (0 B heap)** |
| **Datasheet Peak Power Budget (COTS BOM ~₹2,460)** | — | — | **~0.276 W** (vs 2.0 W limit) |

![Survival vs Cascading Permanent Faults](results/plots/survival_vs_faults.png)

---

## Quickstart & Reproducibility

### 1. Linux / WSL / macOS (Full C99 Core + Sanitizers + Monte Carlo Experiments)
```bash
# Build C99 core, run unit/integration tests, ASan+UBSan, and gcov coverage
./build.sh

# Run Python beginner simulator unit tests (29 tests)
python3 -m unittest discover -s tests -v

# Reproduce all 3,600+ C99 Monte Carlo experiments, CSV/JSON datasets, plots & results/SUMMARY.md
python3 experiments/run_experiments.py
```

### 2. Windows + PyCharm (Beginner-Friendly Interactive Python Simulator)
No C compiler or external libraries required to explore the core concepts:
1. Clone this repository in PyCharm.
2. Run `simulator/self_healing_sim.py` to watch Watchdog crash loops vs. Self-Healing recovery live.
3. Read [`docs/lesson1-basics.md`](docs/lesson1-basics.md) for a first-principles 4th-semester ECE walkthrough.

---

## Repository Map

| Path | Description |
| :--- | :--- |
| `c_core/` | Zero-heap C99 embedded engine (`ecc`, `sim_hal`, `journal`, `engine`, `cli`) |
| `tests/` | C99 unit/integration/ASan tests (`test_c_core.c`) + Python simulator tests (`test_simulator.py`) |
| `experiments/` | Reproducible Monte Carlo & plotting harness (`run_experiments.py`) driving `libaegismem.so` |
| `results/` | Auto-generated raw CSV/JSON datasets, execution logs, 4 PNG plots & `SUMMARY.md` |
| `hardware/` | Datasheet-backed hardware architecture, `bom.csv`, and `schematic.svg` |
| `docs/` | `research-and-gap.md`, `architecture.md`, `evidence-report.md`, `round1-design.md`, `lesson1-basics.md` |
| `simulator/` | Pure-Python interactive teaching simulator (`self_healing_sim.py`) for PyCharm |
| `ci/github-actions-ci.yml` | Ready-to-enable GitHub Actions CI workflow (copy to `.github/workflows/ci.yml` on GitHub) |

---

**Project contributor:** INBARASAN S
