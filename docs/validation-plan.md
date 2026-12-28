# AegisMem Engineering Validation Plan

This document defines the implementation scope, evidence rules and validation gates for the AegisMem engineering prototype.

## Scope and evidence rules

The current repository contains a C99 reference engine, a Python simulator, experiment scripts, and a hardware concept. Passing software tests does not establish silicon-level reliability. Every result must be labelled as one of: unit-test evidence, model/simulation evidence, static-analysis evidence, target-build evidence, or measured hardware evidence.

Do not describe simulated recovery latency, power, endurance, or fault rates as measured hardware results.

## Blocking correctness issues to resolve

1. **Cold-reset recovery authority** — the C host model now has a caller-owned NVM image and a cold-boot API that reconstructs the engine, verifies active data and resumes relocation from a verified backup. Its regression test is added but not yet executed. A physical backend and protected Golden Core implementation remain open.
2. **Power-cut realism** — the FFI power-loss sweep now reconstructs a new engine object over the retained NVM image after each injected cut. The C HAL still models coarse torn operations rather than every physical byte/page boundary; the updated harness has not yet been executed.
3. **NOR geometry** — enforce the selected flash part's page-program boundary, erase-sector geometry, one-way bit programming (1 to 0), erase-before-reprogram rule, busy/status behavior, and operation-level interruption semantics. The exact part and datasheet must be pinned before claiming hardware fidelity.
4. **Journal atomicity and quorum** — distinguish three independent replicas from a highest-sequence selection. Use generation-tagged records, integrity checks, a commit marker written last, and an explicit 2-of-3 quorum rule. Fail closed when no quorum exists.
5. **Destructive diagnostics** — destructive checkerboard probing has been removed from the live C recovery path. Recovery uses a verified persistent backup and quarantines the suspect block. Safe diagnosis of isolated spares remains open.
6. **Model parity** — align the Python and C implementations on CRC polynomial, ECC semantics, memory map, address allocation, and recovery state transitions. Differential tests should compare identical fault traces.
7. **Target implementation boundary** — label the existing HAL as simulation until a concrete MCU backend, linker/startup layout, external NOR/FRAM drivers, watchdog/BOR integration, and target build are present and verified.

## Required relocation transaction

The persistent transaction should follow this order:

`HEALTHY -> SUSPECT -> BACKUP_VERIFIED -> DESTINATION_RESERVED -> DESTINATION_ERASED -> DESTINATION_PROGRAMMED -> DESTINATION_VERIFIED -> MAP_COMMITTED -> OLD_REGION_QUARANTINED`

The old active region and backup remain intact until the destination is read back and verified. The mapping update is the transaction's commit point. Boot recovery must resolve incomplete transactions from nonvolatile state alone.


## Current implementation checkpoint

- C cold-boot reconstruction over caller-owned simulated NVM: implemented; regression added, not yet run.
- FFI power-loss harness reconstruction path: implemented; experiment run pending.
- C journal 3-replica / 2-slot quorum and fail-closed corrupt-media handling: implemented; latest changes pending test execution.
- C W25Q page/sector fidelity, real FRAM/SPI drivers, STM32 target image and HIL: still open.
- No latest C compile, sanitizer or experiment result is claimed. GitHub Actions have not been triggered for this checkpoint.

## Verification gates

- Unit tests for ECC/CRC, flash geometry, journal quorum, and relocation invariants.
- Exhaustive interruption tests at every modeled persistent mutation boundary for journal updates.
- Sampled and boundary-focused interruption tests for large NOR erase/program operations, with the abstraction limits documented.
- Cold-boot tests that instantiate a fresh controller over retained NVM after every injected cut.
- Differential C/Python tests using the same deterministic traces.
- Sanitizers and static analysis for host C builds.
- A reproducible target build before claiming MCU firmware support.
- Hardware-in-the-loop power-cut, fault-injection, and electrical measurements before claiming physical validation.

## Hardware claims

Do not freeze the MCU choice or publish pin-level claims until the exact part number, package, datasheet revision, flash erase geometry, SRAM budget, SPI pins, BOR/watchdog behavior, and boot partition are checked together. Keep the protected recovery supervisor in a separately protected internal region; treat external NOR as persistent image/data storage and FRAM as journal/transaction metadata only where the selected parts support the required endurance and timing.

## Acceptance rule

A fix is complete only when its invariant is stated, a regression test demonstrates the invariant, the test command and result are recorded, and any remaining model-versus-hardware limitation is explicit.
