# Performance optimisation and hardware-gate review

**Date:** 2026-12-29  
**Branch:** `challenge`  
**Evidence:** current-source M3 simulation, ARM cross-build, official component datasheets and source inspection. No physical board measurements.

## 1. Current-source performance baseline

CI run [52479465863](https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52479465863) compiled commit `5667ae12fd52` and completed 4,800 paired M3 simulation trials.

| Metric | AegisMem | Dual-bank | Interpretation |
|---|---:|---:|---|
| One sequential fault: verified recovery | 100% | 100% | Both recover in the tested model |
| One fault: model p95 | 134.895 ms | 16.925 ms | AegisMem is about 7.97× slower |
| Nine sequential faults: verified recovery | 100% | 0% | Dual-bank has already exhausted its recovery model |
| Nine faults: model p95 | 1,232.343 ms | 113.725 ms | Dual-bank time is not a successful-recovery comparison |
| Journal commits, mean | 5 at k=1; 39 at k=9 | 1 | AegisMem has significant metadata overhead |
| Erase-count delta, mean | 1 at k=1; 9 at k=9 | 0 | AegisMem pays NOR erase cost |
| Silent corruption observations | 0 / 4,800 | 0 / 4,800 | Only within this injected fault model |

At (k=10..16), AegisMem enters explicit fail-closed in 100% of current-source trials while telemetry remains available. It does not claim task-data recovery beyond the tested reserve capacity.

These are deterministic host-model timings, not measured MCU wall-clock latency. The M3 test injects sequential permanent stuck-at faults into the currently active block for task 0. It is not a random multi-task fault distribution or a physical reliability test.

## 2. Hardware timing facts that constrain optimisation

- The current STM32L432 startup profile uses 4 MHz MSI. SPI1 is configured at PCLK/4, therefore 1 MHz SCK. NOR and FRAM share SPI1 with separate chip-selects.
- Winbond W25Q16RV supports up to 133 MHz SPI clock. Its datasheet specifies 4 KiB sector erase at 30 ms typical / 240 ms maximum and page program at 0.25 ms typical / 2 ms maximum. The driver uses a 300 ms sector-erase timeout and 20 ms page-program timeout. Datasheet: https://cdn.ozdisan.com/public/product/assets/W25Q16RV.pdf
- RAMXEED MB85RS64T supports up to 10 MHz SPI and specifies at least (10^{13}) read/write operations per byte. Datasheet: https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v1-E.pdf
- TI TPS3828 WDI is retriggered by a negative transition. Rev O specifies watchdog timeout min 0.9 s / nominal 1.6 s / max 2.5 s, and RESET delay min 120 ms / nominal 200 ms / max 300 ms. Datasheet: https://www.ti.com/lit/ds/symlink/tps3828.pdf

The 250 ms main-loop delay is not a worst-case execution-time proof. The full interval between WDI edges includes the engine tick, all SPI transactions, NOR internal busy time, FRAM quorum operations, interrupt latency and the loop delay. The current 300 ms NOR timeout is below the TPS3828's 0.9 s minimum watchdog timeout, but that alone does not prove the complete tick fits. Measure the WDI interval with a logic analyser during worst-case erase, retries and recovery; do not infer it from nominal datasheet values.

## 3. Ranked performance opportunities

### P1 — Skip unnecessary NOR erase on verified-erased spare blocks

The current `write_and_verify_block()` path erases every candidate before programming it. A newly manufactured NOR spare is already in the erased all-1 state. A safe optimisation is to read the candidate first and skip erase only when every payload byte, ECC byte and stored CRC byte is exactly `0xFF`.

Safety conditions:
1. A read error must abort the operation; it must never be interpreted as erased.
2. A non-erased candidate still requires a quorum-committed erase intent before erase.
3. A partially erased candidate after power loss must be treated as non-erased and fully erased again.
4. Destination readback and CRC/ECC verification remain mandatory before mapping commit.
5. The simulator must initialise NOR cells to the physical erased state (`0xFF`), not zero-filled RAM.

Expected effect: remove one 30 ms typical / 240 ms maximum erase and one erase-cycle increment when the selected spare is already blank. The additional blank-check read costs SPI time. This is a candidate optimisation, not yet implemented or benchmarked in this revision.

### P2 — Increase SPI throughput with controlled clock profiles

The board currently runs a 1 MHz SPI1 clock even though the selected FRAM is rated to 10 MHz and the NOR supports much higher. A low-risk first experiment is 2 MHz SCK using the existing 4 MHz peripheral clock and /2 prescaler. A later 4–8 MHz profile would require a higher MSI/system-clock configuration and a fresh review of voltage scaling, flash wait states, UART baud, power and signal integrity.

Do not claim an 8× system speedup from an 8× bus clock: NOR erase/program internal times are not reduced by SPI clock changes. The performance gain must be measured end-to-end.

### P3 — Reduce journal commit amplification without weakening crash consistency

The current-source M3 baseline averages five journal commits for one relocation and 39 for nine. Review each commit against the recovery transaction state machine. Batching is allowed only when the following order remains invariant:

- verified source before recovery;
- durable quorum intent before any destructive erase;
- verified destination readback before changing the active mapping;
- durable mapping commit before declaring the task recovered.

Do not remove a commit merely to improve the benchmark. Add power-cut injection at every new commit boundary and prove recovery chooses either the old valid mapping, the new verified mapping, or explicit fail-closed.

### P4 — Separate physical failure domains

The current design has one NOR die and one FRAM die on a shared SPI1 bus. The three logical journal replicas reside in one FRAM die; the active and backup task blocks reside in one NOR die. This is logical redundancy, not independent hardware redundancy. A failed FRAM die loses all journal replicas; a failed NOR die loses all task copies.

A future board revision needs multiple physical NVM dies, bus separation where practical, explicit power-domain analysis, and a fault-domain matrix. Merely adding chip-selects on the same bus and supply does not eliminate shared bus or power common causes.

## 4. Proposed innovation methodology: Evidence-Gated Recovery Pipeline

The defensible system-level contribution is an integrated recovery protocol in which every stage produces evidence required by the next stage:

1. **Detect and classify:** ECC/CRC and source/backup checks classify the fault.
2. **Prove the source:** only a verified backup with the expected task identity/version/CRC may be used.
3. **Commit destructive intent:** quorum-persisted erase intent precedes any required NOR erase.
4. **Prove the destination:** program, read back, and compare payload/ECC/CRC before remapping.
5. **Commit and supervise:** persist the new mapping, then allow WDI servicing only when the engine is healthy or the persistent recovery map advanced during the tick.

This is an evidence-carrying integration methodology, not a claim that SECDED, CRC, journaling, majority voting or watchdogs were invented here. Its value is the explicit coupling of data-integrity evidence, transactional persistence, bounded degradation and progress-aware supervision.

## 5. Release gates still open

- Physical power cuts during NOR erase/program and FRAM journal updates.
- WDI edge, RESET pulse, timeout tolerance and worst-case cycle interval on the assembled board.
- Runtime stack watermark and interrupt nesting.
- Rail transient/current/thermal measurements and endurance testing.
- Independent NVM failure-domain design and review.
- KiCad ERC/DRC, BOM/MPN/connector review and independent DFM approval for the exact fabrication release.
- No manufacturing or safety certification claim until these are closed.
