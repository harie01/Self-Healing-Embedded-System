> **HISTORICAL BASELINE — 2026-12-27.** This report describes an earlier architecture and earlier test counts. It is retained for provenance, not as the current acceptance record. The current Rev B2-J / journal-v3 status is in [release-readiness](release-readiness.md), [verification matrix](verification-matrix.md), and [live audit addendum](audit/live-readiness-2026-12-29.md). Do not use this historical report's component selections, file paths, test counts or implementation gaps as current facts.

# AegisMem Engineering Acceptance Report

**Repository:** `harie01/Self-Healing-Embedded-System`  
**Local verification date:** 2026-12-27 UTC

## 1. Scope and requirements interpretation

The project requirements define a low-power (less than or equal to 2 W), resource-constrained MCU, FPGA, or firmware architecture using commercial parts or synthesizable logic. The system must detect permanently failed memory blocks, isolate them, relocate critical data or tasks, and preserve telemetry/control in a safe degraded mode. The design also addresses constrained telemetry bandwidth and power-loss-safe relocation.

This report therefore distinguishes four evidence classes:

- **Implemented:** source code or documentation exists.
- **Tested:** an executable local test passed and its output is retained.
- **Simulated:** behavior was exercised by a host model or fault-injection HAL.
- **Target/physical:** compiled for a named MCU or measured on hardware. No target or physical claim is made unless explicitly stated.

The requirements define the system-level problem, not a mandatory implementation. SECDED, CRC, TMR, SHA-256, the selected MCU, and the selected flash/FRAM devices are engineering design choices rather than externally mandated components.

## 2. Requirement traceability matrix

| Project requirement | Design component | Implementation / evidence | Verification status | Remaining gap |
|---|---|---|---|---|
| Resource-constrained node, <=2 W | STM32L432KC concept plus SPI NOR/FRAM architecture | `hardware/hardware-architecture.md`; `hardware/bom.csv` | Architecture calculation only | No assembled board or measured power; MCU firmware not built |
| Commercially available or synthesizable implementation | COTS component concept and portable C99 host engine | `c_core/`; `hardware/hardware-architecture.md` | C99 host implementation tested | No STM32 backend, linker/startup files, or FPGA RTL |
| Detect permanent memory-region faults beyond single-bit glitches | SECDED + CRC32C inspection; deterministic stuck-at injection | `c_core/src/aegismem_engine.c`; `c_core/src/aegismem_sim_hal.c`; `tests/test_c_core.c` | Simulated C tests passed, including permanent stuck-at cases | C HAL is logical-block based and not device-accurate; diagnostic coverage is bounded |
| Isolate bad blocks | Persistent `block_state` quarantine and failure counters | `c_core/include/aegismem_types.h`; engine and journal sources | Tested in C integration suite | No physical bad-block/remap controller |
| Relocate critical tasks | Verified persistent backup; erase/program/readback/verify; mapping commit after verification | `c_core/src/aegismem_engine.c` | Tested in C, Python, and experiment harness | Firmware/code relocation is modeled as data blocks, not position-independent executable firmware |
| Keep telemetry/control alive | Task priorities, optional-task shedding, fail-closed critical-data state, 20-byte telemetry | `c_core/src/aegismem_engine.c`; `aegismem_types.h` | Tested in cascading-fault and Golden Core cases | Golden Core is a reserved data reference plus an 80-byte integrity anchor; no executable recovery monitor or protected MCU supervisor |
| Safe degraded operation | Optional-task shedding and sticky fail-closed critical-data state | c_core engine/journal and tests | Host-tested, including spare exhaustion and legacy-state rejection | No executable Golden recovery monitor; physical diagnostic telemetry not qualified |
| Minimal ground bandwidth / intermittent comms | Compact binary telemetry packet with CRC32C | `aegis_encode_telemetry()` and packet tests | Packet encoding/verification tested | Link driver and field protocol are not implemented |
| Anti-bricking during relocation | TMR journal, alternating slots, exact 2-of-3 quorum, durable quarantine, cold-boot resume | `c_core/src/aegismem_journal.c`; `aegis_engine_cold_boot()`; Python model | C power-cut tests, cold-boot test, Python byte-cut campaign, and 300-trial harness passed | Power cuts are simulated, not analog brownouts or silicon-internal torn operations |
| Preserve a recoverable copy | Backup is read and verified before quarantine/relocation; backup remains reserved | `read_verified_task_backup()` and allocation logic | Tested, including corrupt-backup fail-closed regression | Backup common-mode failure remains an explicit fail-closed risk |
| Integrity verification | Hamming(72,64) SECDED and CRC32C; SHA-256 in Python model | `c_core/src/aegismem_ecc.c`; `challenge_model/model.py` | C ECC vectors, CRC vectors, and Python tests passed | No authenticity: CRC/SHA-256 alone do not authenticate hostile writers |
| Persistent fault metadata | Fault map with generation, state, mappings, counters and CRC; FRAM journal replicas | `aegismem_types.h`; `aegismem_journal.c` | Journal quorum, semantic validation, torn-write tests passed | FRAM driver is not implemented |
| Recovery after reset / cold boot | Caller-owned simulated NVM and controller reconstruction | `aegis_engine_factory_init_with_hal()` and `aegis_engine_cold_boot()` | C cold-boot regression passed | No physical reset/power-domain validation |
| Bounded memory and execution overhead | Static C structures; no heap; fixed task/block counts | `aegismem_engine_t`; generated experiment summary | `sizeof(engine)=20032`, `sizeof(fault_map)=112`, telemetry 20 B; host experiment completed | Size/timing are host-model values, not MCU measurements |
| Watchdog/reset integration | Hardware watchdog and supervisor concept | `hardware/hardware-architecture.md` | Design-only | No startup code, watchdog driver, BOR tests, or HIL evidence |

## 3. Audit findings and priority

### P0 — strict build was red before this change; fixed and verified

The backup-corruption regression used a conditional expression that violated the repository's `-Wconversion -Werror` policy. After that warning was fixed, the test still injected only a single stuck bit, which SECDED correctly repaired; it therefore failed to test fail-closed behavior. The assertion also compared an active word before intentional fault injection. The regression now injects two deterministic opposite-polarity bits into the backup and compares the active word after injection. The changed file is `tests/test_c_core.c`.

Impact: the branch could not complete its documented build or sanitizer gates, and the intended corrupt-backup safety property was not actually tested.

### P1 — C HAL is not W25Q16JV-accurate; open

`c_core/src/aegismem_sim_hal.c` models logical 292-byte records and whole-block operations. It does not enforce 256-byte page boundaries, NOR 1-to-0 programming, 4 KiB sector alignment, erase-before-program, command status polling, or device timeout behavior. The Python reference model does enforce page/sector geometry, but the C and Python storage models are not behaviorally equivalent.

Impact: host recovery results cannot be interpreted as proof of correctness on the proposed NOR device. This is the highest-value next implementation item.

### P1 — physical recovery architecture is not implemented; open

The repository contains a BOM and an SVG concept, but no editable KiCad project, STM32 target build, linker/startup configuration, protected Golden Core region, real SPI drivers, watchdog/BOR integration, Renode/QEMU target image, or hardware-in-the-loop evidence.

Impact: low-power embedded platform, power, timing, and unattended-recovery claims remain architectural or simulated only.

### P1 — Golden Core authority is not independent in the C host model; open

The C engine regenerates a deterministic Golden Core reference image in controller RAM at startup. This is useful for a host model but does not provide an immutable, independently trusted recovery authority after corruption of controller state or firmware.

Impact: the safe-mode concept is tested as a software model, not as a protected boot/recovery root.

### P2 — diagnostic classification is conservative, not silicon diagnosis

The recovery path avoids destructive probing of live data and treats failed integrity inspection as storage-integrity failure, then quarantines and relocates from the persistent backup. That is safer than claiming a transient read error proves a permanent stuck-at fault, but it does not establish a physical permanence diagnosis.

Impact: the implementation meets the safety intent in simulation but needs a target-specific health-test policy and fault-classification evidence.

### P1 — priority-aware failure handling and journal error propagation fixed in this update

An unrecoverable active/backup pair for an important or optional task previously escalated to `SYS_CRASHED` even when critical telemetry/control tasks were still healthy. The engine now persists `TASK_SHED` and `SYS_DEGRADED` for non-critical tasks, while critical-task loss still fails closed. Journal errors from quarantine, spare isolation, fallback, and mapping commits are propagated; commit metrics increment only after successful commits, and recovery metrics are not recorded for failed or shed operations.

Regression: `test_optional_task_loss_sheds_without_bricking` injects uncorrectable faults into optional task 3's active and backup blocks and verifies that critical telemetry remains alive.

### P2 — integrity is not authenticity

CRC32C, SECDED, and SHA-256 detect or identify many accidental corruptions. None authenticates a hostile writer or prevents rollback/substitution. Authenticated firmware/state updates require a protected key and signature/MAC design, which is outside the current prototype.

## 4. Verification record

The following commands were executed locally on `challenge` after the test fix. Full logs are retained outside the repository workspace under `/home/ubuntu/ec02/baseline/`.

```text
./build.sh
  strict C99 syntax check: passed
  C99 integration suite: 21 passed, 0 failed
  ASan/UBSan suite: 21 passed, 0 failed
  gcov: 89.85% lines executed; 69.95% of engine branches taken at least once

python3 -m unittest discover -s tests -v
  42 tests passed, 0 failed

make analyze
  strict GCC syntax check passed
  cppcheck not installed; no cppcheck result is claimed

python3 experiments/run_experiments.py
  compiled C FFI harness completed
  deterministic raw CSV/JSON/log/plot artifacts regenerated
```

The experiment harness reports simulated results only. It executed 3,600 cascading-fault trials, 300 power-cut trials, 400 FRAM corruption trials, 50 wear-out trials, and latency samples using the repository's deterministic experiment code. In the regenerated run, simulated AegisMem survival was 49% at 10 injected permanent faults and 19% at 12 faults. These counts and percentages are evidence of one deterministic run, not a reliability guarantee. In particular, the current generated summary correctly reports 100% modeled integrity retention for power-cut trials and 0% modeled integrity retention when two or more of three journal replicas are corrupted; neither result is physical validation.

## 5. Acceptance status

| Acceptance class | Status | Basis |
|---|---|---|
| Source-level implementation | Pass for host prototype | C engine, journal, ECC, fault injection, Python reference model, experiment harness |
| Unit/integration tests | Pass | 21/21 C and 42/42 Python tests |
| Sanitizer tests | Pass | ASan/UBSan C suite, 21/21 |
| Strict compiler/static gate | Pass with stated limitation | GCC warnings-as-errors passed; cppcheck unavailable |
| Deterministic host simulation | Pass | Experiment harness completed and artifacts regenerated |
| C/Python differential equivalence | Not accepted | No identical-trace differential runner exists; models intentionally differ in storage geometry |
| Target firmware build | Not started | No named MCU toolchain/linker/startup artifact |
| Virtual platform execution | Not started | No Renode/QEMU target image |
| Hardware/EDA validation | Not accepted | SVG/BOM are not an editable KiCad design; no board or HIL data |
| <=2 W power requirement | Architecture estimate only | No instrumented measurement |
| Long-term reliability | Not accepted | No endurance, retention, radiation, EMC, or field data |

## 6. Reproduction

From the repository root:

```bash
./build.sh
python3 -m unittest discover -s tests -v
make analyze
python3 experiments/run_experiments.py
```

The experiment command requires the shared library produced by `./build.sh`. Do not quote generated latency, power, survival, or reliability values without also stating that they are simulated C-host results and identifying the run artifacts under `results/`.

## 7. Next engineering gates

1. Replace the logical C block HAL with a W25Q-compatible page/sector model and make the Python/C fault traces comparable.
2. Add a named STM32 target backend, linker/startup layout, protected recovery region, watchdog/BOR code, and cross-build CI.
3. Add an editable KiCad project and verify every pin and power assumption against pinned datasheet revisions.
4. Add exhaustive operation-boundary power-cut tests for the new geometry-aware HAL.
5. Implement a differential runner that applies identical seeded traces to C and Python and records every divergence.
6. Add HIL procedures and raw measurements for power, timing, SPI behavior, reset, and brownout recovery.

No claim of 100% reliability, physical self-healing, target execution, or hardware validation is warranted by this report.
