# Design Hacks 2026 — Round 1 Submission: EC-02 (AegisMem)

**Track:** ECE — Problem Statement EC-02  
**Title:** *AegisMem: Self-Healing Embedded Systems When Memory Hardware Fails Permanently*  
**Team:** The Maniacs | Panimalar Engineering College, ECE  

---

## 1. Problem Analysis & Root Cause Identification
In deep-space probes, subsea observatories, and remote industrial nodes, memory hardware cannot be physically replaced. Over years of radiation, thermal cycling, and program/erase wear, memory cells develop **permanent stuck-at-0 / stuck-at-1 faults** (as demonstrated by NASA's [Voyager 1 FDS memory failure in 2023–2024](https://blogs.nasa.gov/voyager/2024/04/04/engineers-pinpoint-cause-of-voyager-1-issue-are-working-on-solution/) and [Mars Rover Opportunity's Bank 7 flash wear-out in 2014–2015](https://www.jpl.nasa.gov/news/opportunity-working-in-no-flash-mode-for-now/)). Standard watchdog timers fail catastrophically because rebooting jumps back into the exact same dead memory address, causing an infinite crash-reboot loop.

## 2. Objectives & Scope
- **Power Constraint:** Total COTS node power strictly <= 2.0 W (our datasheet-backed design peaks at **~0.276 W**).
- **Autonomous Self-Healing:** Detect faults beyond single-bit glitches, distinguish transient SEUs from permanent stuck-at faults, blacklist dead blocks permanently, and relocate tasks autonomously.
- **Anti-Bricking Safety:** Survive sudden power loss during relocation or metadata updates with zero bricking, while emitting <= 32 B delta-telemetry packets (**20 B** achieved) for slow/intermittent links.
- **Accessible COTS Hardware:** Built from off-the-shelf industrial chips (~₹2,460 prototype BOM).

## 3. Proposed Solution — The AegisMem Architecture
AegisMem is a **zero-heap (`malloc`-free) C99 firmware + heterogeneous COTS memory architecture** combining:
1. **Dual-Tier Integrity:** Word-level **Hamming(72,64) SECDED** + block-level **CRC32C (Castagnoli)**.
2. **Stuck-At Fault Probing:** Complementary `0xAA/0x55` write/read-back tests so transient SEUs are scrubbed in place instead of wasting spare blocks.
3. **TMR FRAM Fault-Map Journal:** 3 redundant copies (336 B total) stored in $10^{12}$-endurance **MB85RS64V SPI FRAM** with monotonic sequence numbers, per-copy CRC32C, and boot-time auto-healing.
4. **Atomic Write-Verify-Switch Relocation:** Candidate spare blocks in **W25Q16JV SPI NOR Flash** are verified word-for-word before switching the Relocation Table; secretly dead spares are rejected and blacklisted.
5. **Priority-Weighted Task Shedding & Immutable Golden Core:** Non-critical tasks (`DIAGNOSTICS`, `SENSOR_FUSION`) are shed gracefully when spares run out, and an immutable hardware write-protected **Block 0 Golden Core** guarantees emergency 20-byte telemetry even under total memory exhaustion.

## 4. Methodology & Technical Representation
- **Hardware Wiring & Block Schematic:** See `hardware/schematic.svg` and `hardware/hardware-architecture.md` (STM32L432KC + MB85RS64V FRAM + W25Q16JV NOR + TI TPS3823 Supervisor).
- **Software Layered Architecture & State Machine:** See `docs/architecture.md`.
- **Beginner Walkthrough:** See `docs/lesson1-basics.md`.

## 5. Novelty & Feasibility
Unlike static Dual-Bank A/B bootloaders (which fail on a second fault in the backup bank) or $100k+ radiation-hardened TMR aerospace computers (which exceed 2 W), AegisMem achieves **100% simulated telemetry survival up to 12+ cascading permanent faults** and **0% bricking across 300 power-loss torn-write trials** using COTS parts totaling **~₹2,460** and **~0.276 W** peak datasheet power. Full comparison matrix in `docs/research-and-gap.md`.

## 6. Testing & Validation Plan
- **Software Validation (Completed):**
  - Compiled C99 core (`./build.sh`) with `-Wall -Wextra -Werror -pedantic -Wshadow -Wconversion`, **15/15** C tests passing, **ASan + UBSan clean**, **91.14%** gcov line coverage, plus **29/29** Python beginner simulator unit tests passing.
  - Seeded Monte Carlo suite (`experiments/run_experiments.py`) across 3,600+ runs comparing Watchdog vs. Dual-Bank vs. AegisMem; full raw CSV/JSON data and plots in `results/SUMMARY.md`.
- **Physical Hardware Validation (Round 2 Plan):**
  - Assemble Nucleo-L432KC + MB85RS64V + W25Q16JV + TPS3823 + INA219 bench rig; verify real SPI 20 MHz timings on logic analyzer, real < 2 W draw under active erase/TX, and physical MOSFET power-pull anti-bricking tests.
