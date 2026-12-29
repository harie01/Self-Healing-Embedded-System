# AegisMem Engineering Validation Plan

**Baseline:** challenge branch, journal format v2, commit `d1b99550e6807f9a25bbc6f7ad0c7efd431f65bdb8887da9b18d859ffcd36a44`.  
**Latest software verification:** [GitHub Actions run #100 — success](https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52422606313).

## Scope and evidence rules

AegisMem is a firmware-managed recovery demonstrator for selected external non-volatile storage blocks. The repository contains a C99 recovery engine, a Python reference/simulation model, SPI NOR and FeRAM drivers, a physical-storage adapter, a STM32L432 integration path, a KiCad Rev B2-J carrier and a model-driven virtual SPI HIL harness.

Passing software tests does not establish silicon-level reliability. Every result must be labelled as unit-test, model/simulation, virtual-HIL, target-integration host build, ARM target build, static-analysis or measured-hardware evidence.

Do not describe simulated recovery latency, power, endurance or fault rates as measured hardware results. Do not claim that the design repairs memory silicon, supports arbitrary MCU internal flash, or is safety-certified.

## Current implementation checkpoint

- C99 recovery engine with ECC/CRC validation, persistent mapping, backup verification, quarantine, relocation and explicit degraded/fail-closed states: implemented.
- Cold-boot reconstruction over caller-owned simulated NVM: implemented and covered by the passing C regression suite.
- Journal 2-of-3 quorum with two slots per replica and fail-closed corrupt-media handling: implemented.
- Task-shedding transaction ordering: corrected so a reclaimed active block is not erased until the task-shed decision is durable.
- Journal v2 persistent erase-intent counters: implemented; 16 saturating 16-bit per-block counters are part of the fixed-endian 160-byte record.
- Wear-aware spare selection on both host and physical storage backends: implemented using persisted map counters; counters are conservative erase intents, not exact remaining-life estimates.
- Physical NOR/FRAM drivers and STM32L432 target integration: code and target-integration host tests exist.
- Model-driven virtual SPI HIL: passing software-device model; not electrical HIL.
- KiCad Rev B2-J schematic/PCB: recorded clean ERC/DRC at earlier audit; independent DFM and physical fabrication remain open.

## Transaction invariants

1. **Source-before-destruction:** verify the recovery source before erasing or programming a destination.
2. **Durable intent-before-erase:** persist an erase-intent counter and recovery state with a successful journal quorum before runtime NOR erase.
3. **Shed-before-reclaim:** persist the lower-priority task's shed state before reusing its former active block.
4. **Destination-before-map:** commit a new active mapping only after complete destination readback and integrity validation.
5. **Last-known-good preservation:** never erase the only copy that has passed integrity validation.
6. **Cold-boot atomicity:** after any injected interruption, a fresh engine reconstructs either the previous committed mapping or the new committed mapping, never an uncommitted mapping.
7. **Quorum honesty:** require an exact 2-of-3 journal quorum; no majority means fail closed.
8. **Bounded recovery:** retries and watchdog servicing must be bounded and observable; no busy loop may keep the watchdog alive without verified progress.
9. **Wear-accounting honesty:** erase-intent counters may conservatively over-count if power is lost after intent commit but before erase; never interpret them as precise physical wear telemetry.
10. **Failure-domain honesty:** three logical journal replicas on one FeRAM die are not three independent hardware failure domains.

## Latest software verification

Run #91 completed successfully:
- Strict C99 core suite: 32 passed, 0 failed.
- Python unittest discovery: 51 tests run, 0 failures, 1 skipped because the archived M2 dataset was unavailable.
- Cross-platform engineering validation: 13 passed, 0 failed, 0 skipped.
- Target-integration host builds and default/Nucleo driver tests: passed.
- Model-driven virtual SPI HIL: passed.
- Release manifest verification: passed.
- M2 FFI harness: two-trial ABI smoke test passed; this is not the full archived M2 reproduction.

See `docs/verification-matrix.md` for evidence classification and the older CAD/ARM evidence that must be refreshed.

## Journal format and compatibility

Journal v2 is 160 bytes per slot. Six alternating slots consume 960 bytes of the 8-KiB FeRAM. It adds 16 saturating 16-bit erase-intent counters. The engine increments and commits the counter before issuing a runtime NOR erase. A power cut between commit and erase may conservatively over-count one erase attempt.

Journal v2 is not backward-compatible with v1 records. The prototype has not been physically provisioned, so fresh factory provisioning is the current path. Before any deployed product supports upgrades, implement and test transactional v1-to-v2 migration or a controlled service re-provisioning process.

## Remaining feasibility and validation gates

### Gate A — software and model
- Add state-machine invariant assertions around every journal and NOR mutation boundary.
- Extend power-cut campaigns to cover every replica write, commit-marker write, wear-intent commit, erase, page program, readback and mapping commit.
- Keep C/Python differential traces aligned.
- Run sanitizers and static analysis after every recovery-engine change.

### Gate B — target firmware
- Rebuild runtime and factory STM32L432KC ELF images with a pinned ARM GNU toolchain.
- Re-run ELF/vector/section/heap/linker checks after journal v2.
- Regenerate stack-usage reports and measure the current engine/map sizes; previous 240-B engine-context and 112-B fault-map figures are obsolete.
- Verify NOR JEDEC ID/SFDP and FeRAM RDID against the exact approved MPNs.

### Gate C — electrical prototype
- Obtain independent schematic/BOM/footprint/DFM review before fabrication.
- Assemble the B2-J carrier and inspect solder joints, orientation and connector fit.
- Current-limited first power-up; measure rail voltage, ripple and current.
- Scope SPI SCK/MOSI/MISO/CS, WDI and RESET.
- Verify NUCLEO revision, bridge states and safe 3.3-V-only interface.

### Gate D — physical fault-injection HIL
- Controlled power cuts during real NOR page program and sector erase.
- Controlled reset during FRAM journal update.
- SPI device absent, wrong ID, stuck BUSY, bus faults and readback mismatch.
- Verify cold boot, mapping, fail-closed behaviour and diagnostic output after each event.
- Measure full recovery-cycle time against the supervisor's minimum watchdog timeout with margin.

### Gate E — product qualification
- Environmental, EMC, ESD, vibration and lifetime tests appropriate to the target application.
- Manufacturing test coverage, traceability and service diagnostics.
- Supply continuity and PCN/PDN lifecycle review.
- Safety analysis and independent review before any safety-related deployment.

## Acceptance rule

A fix is complete only when its invariant is stated, a regression test demonstrates it, the latest non-cancelled CI run passes, and the model-versus-hardware limitation is explicit. Physical claims require measured evidence from the assembled prototype.
