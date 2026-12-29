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

The pre-erased spare fast path was applied between the previous current-source baseline (commit `5667ae12`) and the latest campaign (commit `d16f2850`). It reduced the one-fault M3 p95 from 134.895 ms to 79.191 ms (41.3%) and the nine-fault p95 from 1,232.343 ms to 847.215 ms (31.3%). At nine faults, mean erase delta fell from 9 to 2 and mean journal commits from 39 to 32.

These are deterministic host-model timings, not measured MCU wall-clock latency. The M3 test injects sequential permanent stuck-at faults into the currently active block for task 0. It is not a random multi-task fault distribution or a physical reliability test.

### Latest current-source M2 campaign after both optimisations

CI run [52481230857](https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52481230857) also ran 1,800 complete-health-cycle M2 trials (100 per scenario/architecture). All six scenarios completed across AegisMem, dual-bank and watchdog-only modes; the campaign recorded zero silent corruption and no exhausted recovery-pending cycles.

| AegisMem scenario | Original 1 MHz p95 | Final 2 MHz p95 | Mean erase delta final | Mean journal commits final |
|---|---:|---:|---:|---:|
| Single-bit transient | 140.051 ms | 42.581 ms | 0 | 4 |
| Double-bit transient | 140.020 ms | 42.552 ms | 0 | 4 |
| Permanent stuck-at | 140.051 ms | 42.581 ms | 0 | 4 |
| Bad first spare | 230.169 ms | 104.025 ms | 1 | 6 |
| Two critical blocks | 272.635 ms | 81.295 ms | 0 | 7 |

The active-and-backup-corrupt scenario remains an explicit unrecoverable outcome; it is not counted as successful recovery. The campaign is software simulation, not physical timing.

## 2. Hardware timing facts that constrain optimisation

- The current STM32L432 startup profile uses 4 MHz MSI. SPI1 is now configured at PCLK/2, therefore 2 MHz SCK. NOR and FRAM share SPI1 with separate chip-selects.
- Winbond W25Q16RV supports up to 133 MHz SPI clock. Its datasheet specifies 4 KiB sector erase at 30 ms typical / 240 ms maximum and page program at 0.25 ms typical / 2 ms maximum. The driver uses a 300 ms sector-erase timeout and 20 ms page-program timeout. Datasheet: https://cdn.ozdisan.com/public/product/assets/W25Q16RV.pdf
- RAMXEED MB85RS64T supports up to 10 MHz SPI and specifies at least (10^{13}) read/write operations per byte. Datasheet: https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v1-E.pdf
- TI TPS3828 WDI is retriggered by a negative transition. Rev O specifies watchdog timeout min 0.9 s / nominal 1.6 s / max 2.5 s, and RESET delay min 120 ms / nominal 200 ms / max 300 ms. Datasheet: https://www.ti.com/lit/ds/symlink/tps3828.pdf

The 250 ms main-loop delay is not a worst-case execution-time proof. The full interval between WDI edges includes the engine tick, all SPI transactions, NOR internal busy time, FRAM quorum operations, interrupt latency and the loop delay. The current 300 ms NOR timeout is below the TPS3828's 0.9 s minimum watchdog timeout, but that alone does not prove the complete tick fits. Measure the WDI interval with a logic analyser during worst-case erase, retries and recovery; do not infer it from nominal datasheet values.

## 3. Ranked performance opportunities

### P1 — Verified-erased spare fast path: implemented and benchmarked

The current `write_and_verify_block()` path now reads the destination first and skips erase only when every payload word, ECC byte and stored CRC byte is exactly `0xFF`. The simulator now models a fresh NOR die as erased (all ones), not zero-filled RAM.

Safety conditions implemented and tested:
1. A read error aborts before erase and is quarantined; it is never interpreted as erased.
2. A non-erased candidate still requires a quorum-committed erase intent before erase.
3. A partially erased candidate after power loss is treated as non-erased and fully erased again.
4. Destination readback and CRC/ECC verification remain mandatory before mapping commit.
5. Tests cover fresh erased state, blank-spare relocation with no erase, programmed-spare power cut during erase, wear-out handling, and read-locked spare rejection.

Measured in the current-source M2 campaign (1,800 trials, 100 per scenario/architecture):
- Normal one-fault p95 fell from 140.020–140.051 ms to 84.318–84.347 ms (about 39.8%).
- Two-critical-block p95 fell from 272.635 ms to 161.227 ms (40.9%).
- Normal one-fault erase-count delta fell from 1 to 0; mean journal commits fell from 5 to 4.
- In the M3 (k=9) campaign, mean erase delta fell from 9 to 2 and model p95 fell from 1,232.343 ms to 847.215 ms.

These are host-model measurements. The extra blank-check read adds SPI time; physical latency, actual erase skips and endurance benefit must still be confirmed on the assembled board.

### P2 — 2 MHz shared SPI1 profile: implemented; physical timing gate open

The STM32L432 target now uses the 4 MHz MSI peripheral clock divided by two, giving 2 MHz SPI1 SCK. The firmware board constant and simulation timing model are checked for equality by the target-integration host tests. This is within the selected MB85RS64T's 10 MHz maximum and W25Q16RV's 133 MHz maximum. The latest ARM build and validation run passed.

Current-source M2/M3 simulation shows the effect of the 2 MHz model:
- M2 single-bit p95: 84.347 ms at 1 MHz -> 42.581 ms at 2 MHz.
- M2 two-critical-block p95: 161.227 ms -> 81.295 ms.
- M3 one-fault p95: 79.191 ms -> 39.825 ms.
- M3 nine-fault p95: 847.215 ms -> 455.673 ms.

These are model outputs calculated from the SPI wire time and component timing assumptions. They are not measured board latencies. The first hardware test must capture SCK, CS, MISO/MOSI and WDI while exercising both NVM devices, then measure current and temperature. The 2 MHz setting is datasheet-bounded, not yet measured on the PCB. A later 4–8 MHz profile would require a higher MSI/system-clock configuration and a fresh review of voltage scaling, flash wait states, UART baud, power and signal integrity. NOR erase/program internal times are not reduced by SPI clock changes.

### P3 — Reduce journal commit amplification without weakening crash consistency

The final 2 MHz current-source M3 baseline averages four journal commits for one relocation and 32 for nine. The pre-erased spare path removes the erase-intent commit when no erase is needed. Review every remaining commit against the recovery transaction state machine. Batching is allowed only when the following order remains invariant:

- verified source before recovery;
- durable quorum intent before any destructive erase;
- verified destination readback before changing the active mapping;
- durable mapping commit before declaring the task recovered.

Do not remove a commit merely to improve the benchmark. Add power-cut injection at every new commit boundary and prove recovery chooses either the old valid mapping, the new verified mapping, or explicit fail-closed.

### P4 — Separate physical failure domains

The current design has one NOR die and one FRAM die on a shared SPI1 bus. The three logical journal replicas reside in one FRAM die; the active and backup task blocks reside in one NOR die. This is logical redundancy, not independent hardware redundancy. A failed FRAM die loses all journal replicas; a failed NOR die loses all task copies.

A future board revision needs multiple physical NVM dies, bus separation where practical, explicit power-domain analysis, and a fault-domain matrix. Merely adding chip-selects on the same bus and supply does not eliminate shared bus or power common causes.

## 5. Current physical failure-domain matrix

| Failure domain | Current containment | Remaining common-cause exposure |
|---|---|---|
| STM32L432 MCU die | External TPS382x supervisor can reset the MCU | MCU loss stops all six modeled services |
| 3.3 V supply | Local decoupling and voltage supervision | A common rail collapse affects MCU, NOR, FRAM and supervisor |
| SPI1 bus | Separate chip selects isolate protocol transactions | One bus/peripheral/pin failure can block both external memories |
| W25Q16RV NOR die | Block-level active/backup copies and spare relocation | Active and backup blocks are on the same NOR die |
| MB85RS64T FRAM die | Three logical journal replicas and 2-of-3 decoding | All three replicas are on the same physical FRAM die |
| TPS382x supervisor | Independent watchdog IC | Supervisor power, WDI routing and reset net are board-level common points |
| UART | Diagnostic channel is separate from data path | UART failure removes telemetry, not persistent memory itself |

The current design therefore has **logical redundancy but no independent physical NVM redundancy**. A failed NOR package can remove active and backup data together; a failed FRAM package can remove every journal replica. The M3 fault campaign does not test package, bus, rail or MCU failures.

## 6. Revision-C independent-domain concept

A hardware revision intended to tolerate component-level failures should:
- place primary and backup data on separate NOR dies, routed through separate SPI controllers where the MCU pin mux permits;
- place the three journal replicas on three physical NVM devices and distribute them across independent interfaces (for example SPI1, SPI2 and a separately validated I2C/bit-banged interface);
- separate storage supply branches and characterize brownout propagation rather than assuming that separate chip selects imply independence;
- retain the external supervisor on a separately analysed reset/power path;
- add fault-injection points for one memory die, one bus, one rail and one controller failure at a time;
- complete an FMEA/common-cause review and independent DFM/BOM/MPN approval before fabrication.

This is a design proposal, not a current capability or approved PCB revision.

## 7. Proposed innovation methodology: Evidence-Gated Recovery Pipeline

The defensible system-level contribution is an integrated recovery protocol in which every stage produces evidence required by the next stage:

1. **Detect and classify:** ECC/CRC and source/backup checks classify the fault.
2. **Prove the source:** only a verified backup with the expected task identity/version/CRC may be used.
3. **Commit destructive intent:** quorum-persisted erase intent precedes any required NOR erase.
4. **Prove the destination:** program, read back, and compare payload/ECC/CRC before remapping.
5. **Commit and supervise:** persist the new mapping, then allow WDI servicing only when the engine is healthy or the persistent recovery map advanced during the tick.

This is an evidence-carrying integration methodology, not a claim that SECDED, CRC, journaling, majority voting or watchdogs were invented here. Its value is the explicit coupling of data-integrity evidence, transactional persistence, bounded degradation and progress-aware supervision.

## 8. Release gates still open

- Physical power cuts during NOR erase/program and FRAM journal updates.
- WDI edge, RESET pulse, timeout tolerance and worst-case cycle interval on the assembled board.
- Runtime stack watermark and interrupt nesting.
- Rail transient/current/thermal measurements and endurance testing.
- Independent NVM failure-domain design and review.
- KiCad ERC/DRC, BOM/MPN/connector review and independent DFM approval for the exact fabrication release.
- No manufacturing or safety certification claim until these are closed.
