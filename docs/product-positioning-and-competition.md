# AegisMem Product Positioning and Competition

**Decision record — 28 December 2026**

## Product thesis

Develop AegisMem as a small-footprint, application-aware persistent-data recovery layer and validation demonstrator for embedded controllers. It is not a general-purpose RAM replacement, an operating system, a flash translation layer for mass storage, or a certified safety product.

The first demonstrator protects a fixed set of critical data blocks. It checks integrity, uses a separately stored verified backup, records persistent mapping/fault state, isolates a failed block, and relocates data to a verified spare. Task priorities allow controlled degradation when recovery resources are exhausted.

**Product promise:** when a supported persistent-data fault occurs, AegisMem either restores a verified copy and records the recovery, or enters an explicit fail-closed state. It must never silently report unverified data as recovered.

## Intended first users

Initial target: developers of small industrial/edge controllers that store calibration, configuration, machine state or compact critical records in external NOR/FRAM.

Do not initially claim automotive safety, medical use, aerospace, SIL/ASIL compliance, arbitrary RAM protection, arbitrary memory-device support or production qualification.

## Competitive reality

AegisMem is not automatically novel because it uses ECC, CRC, backups, journals, watchdogs or block relocation. These are established techniques.

| Existing approach | Established capability | What AegisMem must prove |
|---|---|---|
| Raw NOR + application checks | Low complexity and overhead; application owns recovery | Quantify extra fault coverage and recovery success |
| Mirrored / dual-bank data | Restore from a second copy | Show value from SECDED, persistent fault history, spare relocation and priority-aware degradation |
| littlefs | Copy-on-write, power-loss resilience, bounded RAM and dynamic wear levelling | Do not compete as a filesystem. Compare only relevant data-update/recovery properties |
| MCU ECC / watchdog / PVD | Hardware detection and reset mechanisms where supported | Show how AegisMem complements, rather than replaces, MCU protection |
| Fault-injection/HIL tools | Repeatable test orchestration and evidence generation | Deliver a reproducible storage-specific fault matrix, physical traces and quantitative results |

Reference projects and documentation:
- littlefs: https://github.com/littlefs-project/littlefs
- littlefs design: https://github.com/littlefs-project/littlefs/blob/master/DESIGN.md
- Zephyr flash simulator: https://docs.zephyrproject.org/latest/hardware/peripherals/flash.html
- STM32 security and fault monitoring application note: https://www.st.com/resource/en/application_note/dm00493651.pdf

littlefs already provides power-loss-safe copy-on-write updates, dynamic wear levelling and bounded memory. AegisMem must not claim to outperform it as a filesystem. The defensible distinction is explicit application-level backup verification, SECDED correction/detection, block quarantine/relocation, task-priority degradation and auditable fault outcomes. These advantages remain hypotheses until benchmarked.

## What is actually implemented today

- Portable C recovery engine with watchdog-only baseline, dual-bank baseline and AegisMem mode.
- SECDED (72,64) data-word coding and CRC32C integrity checks.
- Separate active and backup data blocks.
- Persistent FRAM journal with three replicas and two alternating slots per replica; recovery requires a two-replica quorum.
- Spare-block selection, failed-block isolation, readback verification and task-priority degradation.
- STM32L432 firmware profile and physical SPI NOR/FRAM drivers.
- Host-side deterministic corruption and power-cut injection.

This is a fixed-size demonstrator, not a production storage controller. It maps 16 NOR sectors to 16 logical blocks and uses a small fixed task set.

## Important limitations and non-claims

- The 80-byte .golden_core section is an integrity anchor, not executable recovery firmware or an independent bootloader.
- The reserved Golden reference data block is protected by a firmware-level write guard, not physical write protection.
- The current simulator is a digital model, not an analog flash model.
- A modeled power cut does not establish real power-loss behaviour until measured on actual NOR/FRAM.
- The current hardware has not been assembled or tested.
- The system does not protect arbitrary application RAM or automatically repair MCU program flash.
- CRC/SHA integrity is not authentication or tamper resistance.

## Product architecture to target

1. Portable core: storage interface, ECC/CRC, transaction/journal protocol, block mapping and recovery state machine.
2. Device backends: initially verified W25Q16JV and MB85RS64T parts; additional devices only after datasheet and conformance testing.
3. Fault campaign engine: deterministic faults, seeded random campaigns, interruption at every persistent mutation boundary, cold-boot reconstruction and invariant checks.
4. Telemetry/evidence: machine-readable event stream with fault ID, block ID, detection type, recovery action, outcome, generation, latency and firmware hash.
5. Board support: NUCLEO-L432KC reference platform first; portable HAL contract before a second MCU port.
6. Qualification: raw traces, repeatability, endurance, temperature/voltage corners and failure statistics.

### External watchdog integration constraint

For the selected TPS3828, WDI high-impedance does not mean watchdog remains armed: TI Rev O says the IC generates internal WDI pulses in this state to prevent RESET. The prototype therefore requires a 1 kOhm WDI-to-GND resistor. MCU GPIO may remain high-impedance during reset/early startup, but the resistor must hold the supervisor input low. Firmware then drives WDI high after engine initialization so the first successful service edge is falling. This is a hardware requirement and must be checked against the exact fitted supervisor and measured on the bench.

## Mandatory benchmark matrix

Run the same seeded workloads against:
- Baseline A: one copy, CRC detection, no recovery.
- Baseline B: dual-bank/mirrored copy recovery.
- Candidate C: AegisMem with SECDED + FRAM journal + quarantine/relocation.

For filesystem comparisons, create a separate, clearly labelled littlefs experiment. Do not compare unlike abstractions or call it a direct replacement.

For each run record:
- fault class and injection point;
- detection success / false negative;
- recovery success / fail-closed result;
- silent data corruption count (must be zero);
- recovered data hash vs golden reference;
- detection and recovery latency distributions;
- bytes written, erase count and write amplification;
- RAM, flash, CPU and energy overhead;
- seed, compiler, build hash, model version and exact device part numbers.

Report sample count, median, p95, p99, maximum and confidence intervals where applicable. No percentage-improvement headline before this matrix is run.

## Competition / product-readiness gate

AegisMem is not currently a proven winning product. It is a promising demonstrator concept with established building blocks. A competitive submission requires:
1. A crisp fault-tolerance problem statement and honest boundary.
2. At least one reproducible result that materially beats the no-protection and dual-bank baselines on a declared metric without hiding overhead.
3. No silent corruption across exhaustive modeled mutation-boundary cuts and the agreed physical fault campaign.
4. Physical demonstration on the target board with captured SPI, reset, power and UART evidence.
5. A live demonstration that injects a fault, shows detection, restores verified data, and exports the report.
6. A clear explanation of what happens when active and backup copies are both corrupt, journal quorum is lost, spare blocks are exhausted, or reset repeats.

If the benchmark does not show a meaningful advantage, change the algorithm or narrow the product claim. Do not add cosmetic features to disguise a weak result.

## Milestone M1 — physical-write-sequence simulation fidelity

**Status: implemented and host-verified; not physical validation.**

- The host NOR model now mirrors the physical adapter's three page-program commands: payload, ECC bytes, final CRC.
- The model allows deterministic interruption at each page-program command.
- Dedicated C tests assert the partial-media state at all three boundaries and verify the CRC is not accepted as committed.
- The recovery power-cut sweep now advances through modeled FRAM mutations and all NOR program boundaries, and must reach a no-cut iteration before it can pass.
- Latest full host/KiCad verification: 13/13 steps passed; C core suite 22/22; physical-layout suite 4/4; Rev A driver host suite 6/6; Nucleo profile host suite 7/7; Python suite 46/46.
- Four ARM runtime/factory images for Rev A and Nucleo rebuilt and passed ELF/stack static checks.

This is evidence about the software model and target binaries only. It does not prove real flash interruption behaviour.

## Next milestone M2 — comparative benchmark and invariant report

1. Freeze the exact test workload and deterministic seeds.
2. Run the same faults against the watchdog-only, dual-bank and AegisMem modes.
3. For every fault, check recovered content hash, mapping validity, journal quorum, recovery outcome and fail-closed behaviour.
4. Add explicit negative controls: corrupted active + corrupted backup, lost journal quorum, all spares exhausted, interrupted relocation and repeated reset.
5. Record detection/recovery latency, bytes written, erase counts, memory use and firmware size.
6. Export raw CSV/JSON, per-scenario traces and plots; report sample count and distribution statistics.
7. Compare with littlefs only in a separate power-loss-safe file-update experiment, not as a direct apples-to-apples memory-controller competitor.

M2 exit gate: a reproducible result that demonstrates a meaningful advantage over both no-protection and dual-bank baselines, without silent corruption or hiding resource overhead. If that advantage does not appear, revise the algorithm or narrow the product claim.

## After M2 — physical demonstrator

Only after M2 passes should the NUCLEO-L432KC be assembled and used for physical SPI/reset/watchdog capture and controlled fault injection. The first Nucleo board is a test fixture, not the final compact product.
