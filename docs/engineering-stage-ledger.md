> **Superseded snapshot (2026-12-31):** The original 2026-12-30 ledger below predates hosted CAD CI completion and final CI hardening. Its statement that no commit/push occurred and its 28/16/3 count are historical. Current status: 29 closed, 15 partial, 3 open; see docs/audit/grok-fixes-closure.md.

# AegisMem engineering stage ledger — Rev B2-J baseline / B2-K candidate

**Snapshot:** 2026-12-30
**Branch:** challenge
**Pre-change base commit:** a050dbd8142376046704d92c513e0c05ee9f4c3364947f8433152ce5cfb7f072
**Working tree:** modified; no commit or push has been performed in this continuation.
**Release status:** software regression and B2-J/B2-K CAD checks pass locally; B2-K is a separate engineering candidate, not fabrication-approved. Physical validation is not complete.

## Overall status

- Software/host validation, ARM runtime and factory cross-builds, and B2-J/B2-K KiCad checks are passing.
- The 47-finding register is 28 CLOSED, 16 PARTIAL, 3 OPEN. This is not a 100% closure.
- Do not order/fabricate B2-K until P3-3, P3-4 and P3-5 are resolved and the physical-fit review is complete.

## Stage ledger

| # | Stage | Status | Evidence / limitation |
|---:|---|---|---|
| 1 | Architecture and requirements | PASS / PARTIAL | Current architecture and failure domains documented; historical documents still need a repository-wide consistency sweep. |
| 2 | C99 recovery engine and fail-closed policy | PASS | Current host suite passes; explicit SYS_FAIL_CLOSED path and durable journal ordering covered. |
| 3 | NOR/FRAM geometry and power-cut host model | PASS (model only) | FRAM wire slot 192 B; six slots consume 1,152 B of 8 KiB; power-cut model is not physical HIL. |
| 4 | Firmware drivers and physical-storage adapter | PASS (compile + host) | NOR reset/BP/WEL checks; FRAM BP/WEL checks; physical adapter and progress callback; no target-device transaction trace yet. |
| 5 | NUCLEO-L432KC device profile | PASS (configuration + CAD) | PB3/PB4/PB5 SPI1; PA4 NOR CS; PB0 FRAM CS; PB1 WDI; legacy PA5/PA6/PA7 pads explicit no-connect. |
| 6 | A/B boot metadata policy | PARTIAL | Versioned metadata and fault capture exist; .golden_core is not a standalone immutable recovery bootloader and Flash WRP is not programmed. |
| 7 | ARM Cortex-M4 target builds | PASS (cross-build only) | Runtime and factory images built with Arm GNU 15.2.rel1; both ELF checks pass; no physical flash/execute performed. |
| 8 | Static stack/ELF analysis | PASS (static only) | 8,192 B MSP stack reserved; worst reviewed path 3,820 B including conservative exception frame; 4,372 B static margin; runtime watermark not measured. |
| 9 | M2 archived reproduction | PARTIAL / historical | Original archived DLL and campaign artifacts are not fully available for replay; do not cite as current-source reproduction. |
| 10 | M3 sequential fault campaign | PASS (simulation only) | Fresh 2,700 paired trials, 100 per k=1..9 × 3 architectures; source/library/raw CSV hashes verified; task-0 sequential workload only. |
| 11 | Automated regression | PASS (host) | Final integrated runner 18/18 steps, 0 skipped; C core 54/54, E-02 5/5, Python 83 tests (one historical M2 skip), virtual SPI HIL 51/51, KiCad ERC/DRC/pin map and SPICE 17/17. Host/model evidence only. |
| 12 | SPICE feasibility | PASS (behavioural model only) | 17/17 checks; TPS3828 total hysteresis corrected to 30 mV. No transistor-level model or physical electrical proof. |
| 13 | Native carrier PCB + physical HIL | PARTIAL | Rev B2-J and separate B2-K candidate: ERC 0, DRC 0, unconnected 0, parity 0; NUCLEO/J7/WDI map passes. STEP structure passes. Physical fit, assembly, scope measurements and physical HIL remain open. |

## Current CAD verification — Rev B2-J baseline and B2-K candidate

- Schematic: hardware/kicad/aegismem-nucleo-carrier-rev-b2j/aegismem-nucleo-carrier.kicad_sch.
- PCB: hardware/kicad/aegismem-nucleo-carrier-rev-b2j/aegismem-nucleo-carrier.kicad_pcb.
- B2-K candidate schematic/PCB are in hardware/kicad/aegismem-nucleo-carrier-rev-b2k/. R11 is a removable 0R series link between MCU_WDI and WDI_WD; R2 is 47 kOhm on the MCU side.
- Board outline: 62.1 × 48.1 mm; two copper layers.
- KiCad CLI 10.0: ERC 0 violations.
- PCB DRC with severity-all, zone refill and schematic parity: 0 violations, 0 unconnected items, 0 parity issues.
- Connector verifier: 16 NUCLEO assignments pass; J1/CN3 upper, J2/CN4 lower, USB-right mating orientation; PB3/PB4/PB5 SPI1.
- Legacy J2.6/J2.7/J2.8 pads are explicit KiCad no-connect nets. The verifier accepts KiCad's synthetic unconnected net names rather than incorrectly requiring net-code zero.
- STEP structural verifier passes; it does not prove the socket-to-NUCLEO mating fit.
- PB3/D13 shares LD3 through SB15. SCK edge quality with the populated LED load remains a physical measurement.

## Current firmware target verification

- Runtime ELF: build/arm-nucleo/aegismem_stm32l432.elf.
- Factory ELF: build/arm-factory/aegismem_stm32l432.elf.
- Both compile and pass firmware/tools/check_elf.py.
- Runtime .text: 22,864 B; factory .text: 23,176 B; .golden_core: 80 B; .bss: 176 B; .data: 0 B.
- MSP stack reservation: 8,192 B; conservative worst-case call chain: 3,820 B; static margin: 4,372 B.
- No heap allocation/syscall symbols; soft-float target; no VFP/FPU instructions.
- ADC1 VREFINT (channel 0) and temperature sensor (channel 17) are implemented with calibration and timeout; conversion scaling still uses nominal sensor constants and needs factory-calibrated accuracy verification.
- Stack high-water reporting is implemented, but runtime high-water must be measured on hardware.

## M3 current-source campaign

- Evidence: results/m3_current_source_20261230_final/.
- 2,700 paired trials: 100 trials × 9 fault depths × 3 architectures.
- AegisMem application API data availability: 100% for k=1..9; zero silent corruption.
- Nine injected faults average three relocations because the engine relocates at the three-correctable-event threshold. This is expected and is not a nine-relocation result.
- The benchmark is deterministic host simulation, not MCU timing or physical fault injection.
- Dual-bank comparator is not equal-storage N-copy+ECC; random all-task fault placement is not yet covered.

## Current innovation delta

Temporal–Replica Corroboration (TRC) is implemented in the portable C engine. On an ECC/CRC integrity failure it performs two additional full reads; a changing raw sample is logged as READ_INSTABILITY and defers quarantine, backup repair or spare consumption. Regression covers active data, backup verification, background scrub and cold boot. C core 54/54 and final integrated runner 18/18 pass. Physical SPI validation remains outstanding.

## Open hardware and validation gates

1. **P3-3:** add reviewed bulk capacitance, six-signal SPI probe access and weak MISO bias.
2. **P3-4:** add appropriate ESD/series protection and optional pull-ups for J7, or remove/depopulate J7 for the prototype.
3. **P3-5:** rework long CS/3V3 routes and dense 0402 placement, then rerun DRC, DFM and signal-integrity analysis.
4. **P0-5 / physical fit:** complete a 1:1 print overlay and actual NUCLEO mating-fit inspection.
5. **P2-12 / WDI:** B2-K R11/R2 isolation topology passes CAD checks; measure WDI high impedance with R11 removed and normal watchdog/reset operation with R11 populated on the assembled board.
6. Measure SPI waveforms, VDD ripple/current, TPS3828 WDI/RESET timing, internal IWDG reset, worst-case boot/relocation latency and runtime stack high-water.
7. Run physical power-cut, brownout, retention, endurance and fault-injection tests on recoverable media.
8. Add KiCad ERC/DRC to CI and pin the ARM compiler/toolchain and web dependency lockfile.

## Release decision

**Rev B2-K is not fabrication-ready.** The present software and CAD evidence supports an engineering candidate, not a physically qualified board. Do not describe the 47 findings as fully closed until the open hardware items and physical gates above are completed.

## 2026-12-30 research addendum: M4 cross-task fault topology

- New reproducible campaign: `experiments/run_m4_cross_task.py`; verifier: `experiments/verify_m4_cross_task.py`.
- 2,400 paired host-simulation trials: 100 trials at each fault depth k=1..8 across watchdog-only, dual-bank and AegisMem.
- Fault schedules distribute persistent stuck-at events across tasks 0..3 (critical telemetry, critical thermal control, important sensor fusion, optional diagnostics). Each architecture receives the same task/word/bit schedule for each paired seed.
- Full campaign verification passes: paired schedule consistency, all three architectures present per seed, all scheduled AegisMem faults applied, zero AegisMem silent corruption, and source/library/harness/raw CSV hashes and recomputed summary match.
- AegisMem preserved all targeted application data in 100% of trials at each tested fault depth in this deterministic campaign. This is model-only evidence, not physical reliability or a universal guarantee.
- M4 expands task-placement coverage but does not close P2-14: equal-storage N-copy+ECC baseline and duty-cycle-weighted fault placement remain outstanding.
- Challenge CI now runs M4 and uploads raw trials plus provenance summary. P2-15 remains partial; the historical 25-mutant set was not reproduced.

## 2026-12-30 CI hardening addendum

- Challenge target-build now downloads Arm GNU Toolchain 15.2.Rel1, verifies the pinned archive SHA-256, and asserts the GCC 15.2.1 version before building runtime/factory images.
- Web console dependency installation now uses the committed `web/package-lock.json` with `npm ci`; local clean-install production build passes.
- New `.github/workflows/cad-validation.yml` installs the official KiCad 10.0 stable PPA and runs ERC/DRC/schematic parity for both B2-J and B2-K, plus connector-map, STEP and release-manifest checks for B2-J.
- Local B2-K KiCad 10.0.6 verification: ERC 0 violations; DRC 0 violations; unconnected 0; schematic parity 0.
- The hosted CI workflow has not yet run from this unpushed working tree. P3-11 remains PARTIAL until GitHub reports a passing run; this avoids treating authored CI YAML as execution evidence.


## 2026-12-30 B2-L exploratory PCB candidate

- B2-L is a separate experimental branch of the carrier design, not a fabrication revision and not a replacement for B2-K.
- Current KiCad 10.0.6 evidence on the B2-L files: ERC 0 errors / 0 warnings; DRC 71 violations, 3 unconnected pads and 17 footprint errors. The current report is `hardware/kicad/aegismem-nucleo-carrier-rev-b2l/verification/drc.rpt`.
- BOM reference coverage is 46/46 after adding the missing B2-L footprint references. Several passive MPNs remain TBD; coverage does not mean the BOM is purchase-ready.
- B2-L connector-map verification was not run because `pcbnew` was unavailable in the active Python environment. The inherited B2-K pin-map result was replaced with an explicit NOT RUN status.
- P3-3/P3-4/P3-5 remain open. No physical fit, electrical, signal-integrity, watchdog, power-cut or DFM sign-off exists. Do not fabricate B2-L.
