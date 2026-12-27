# Research Benchmark and Verification Methodology

**Target branch:** `challenge`  
**Project:** AegisMem — self-healing embedded memory and recovery prototype  
**Status:** Research baseline; not a claim that the current implementation already satisfies these gates.

This document records external engineering patterns worth adopting, the reason each is relevant, and how they will be translated into AegisMem without copying unrelated project code or overstating equivalence.

## 1. Reference projects and transferable practices

| Reference | Public evidence | Practice to study | AegisMem application | Boundary |
|---|---|---|---|---|
| [littlefs](https://github.com/littlefs-project/littlefs) | About 7.1k GitHub stars at research time; C99; power-loss-safe copy-on-write; bounded RAM; bad-block handling; emulator-backed test suites and parameterized test cases | Transactional metadata pairs, copy-on-write, block-device abstraction, interruption testing, reproducible test permutations | Use as a design reference for metadata atomicity, flash abstraction contracts, and exhaustive power-loss test structure | AegisMem is not a filesystem; do not claim littlefs guarantees apply to our journal |
| [Zephyr](https://github.com/zephyrproject-rtos/zephyr) | About 17.4k GitHub stars at research time; extensive CI, review, static analysis, security and test infrastructure | Layered driver APIs, test automation, static analysis, documented waivers, independent review, fuzzing and release gates | Establish coding standards, hardware abstraction boundaries, CI matrix, static analysis and evidence traceability | Do not claim Zephyr certification or inherit its assurance level |
| [MCUboot](https://github.com/mcu-tools/mcuboot) | About 2.2k GitHub stars at research time; portable secure bootloader, image layout, simulator and test plans | Image validation, boot-state transitions, rollback/recovery semantics, explicit flash layout | Reference for a future firmware-image update/rollback path if the project grows beyond data-block relocation | MCUboot solves firmware boot/update, not arbitrary live-memory relocation |
| [Renode](https://github.com/renode/renode) | Open-source virtual platform for Cortex-M and other architectures; Robot Framework integration and CI-friendly testing | Reproducible virtual hardware, peripheral modeling, automated end-to-end tests, failure snapshots | Evaluate once a concrete MCU target and executable firmware backend exist | A host-side storage model is not a Renode SoC simulation; peripherals must be modeled explicitly |
| [SHiFT](https://github.com/RiS3-Lab/SHiFT) and its [USENIX Security 2024 paper](https://www.usenix.org/conference/usenixsecurity24/presentation/mera) | Peer-reviewed embedded firmware fuzzing research; source repository includes STM32 targets, AFL-derived tooling and hardware setup | Coverage-guided firmware fuzzing, host/target co-execution, fault-oriented testing | Apply fuzzing to parsers, journal decoders, telemetry input, recovery state transitions and HAL fault schedules | SHiFT's published performance/security results are not AegisMem results |
| [Zephyr benchmarking framework](https://testing.zephyrproject.org/doc/safety/develop/test/benchmark.html) | Documents sample-based timing and statistical outputs including mean, standard deviation, standard error, min/max, and control overhead | Repeated samples, overhead controls, machine-readable CSV, noise/caching cautions | Use robust repeated-run benchmark output and preserve raw samples, not just a headline average | Host simulation timing must not be presented as MCU cycle timing |

Star counts are a snapshot of the repository pages at the time this research was prepared and will change. They are popularity signals, not proof of correctness or safety.

## 2. Engineering rules derived from the references

### 2.1 Storage correctness before performance

Adopt the littlefs lesson: model the physical block device accurately before relying on upper-layer recovery logic.

- NOR programming is constrained by page boundaries and one-way bit transitions (1 to 0).
- Erase happens at the device's specified sector/block granularity.
- A successful write call is not proof of persistence; readback and integrity verification are required.
- Metadata updates need an explicit transaction/commit protocol.
- A power cut can occur between any two persistent mutations.
- Keep the previous valid state until the replacement is fully verified and committed.

Do not call a model "W25Q16JV-accurate" until its geometry, command behavior, status/busy timing, and interruption abstraction are checked against the exact datasheet revision.

### 2.2 Boot and firmware-image semantics

Adopt MCUboot's separation of image layout, validation, and boot-state transitions.

AegisMem's current core problem is persistent data/task-state relocation. Executable code relocation is a separate, harder problem involving vector tables, interrupt references, linker placement, relocation records/PIC, execution-from-RAM constraints, and bootloader ownership. Keep these claims separate.

### 2.3 Verification and review discipline

Adopt Zephyr's quality process patterns:

- Build with strict warnings and treat warnings as failures.
- Run unit, integration, property-based, and fuzz tests.
- Run static analysis and sanitizers; record tool versions and findings.
- Require independent review for safety-critical state-machine and persistent-format changes.
- Track every waived finding with rationale, tool/version, revision, and reviewer.
- Keep deterministic seeds and exact commands for every published experiment.

### 2.4 Embedded simulation and fault injection

Renode becomes relevant after a concrete target firmware and supported virtual board/peripherals are selected. Until then, use an explicitly named host-side NVM model and deterministic fault scheduler. Do not market a Python/C model as full-chip simulation.

Use SHiFT's research as inspiration for coverage-guided fuzzing and firmware-aware testing. Start with host-native fuzz targets for all untrusted byte parsers and state decoders; only move to target-side fuzzing when a board and instrumentation toolchain are available.

### 2.5 Benchmark statistics

For each benchmark, publish:
- Exact hardware or host environment, compiler/interpreter versions, flags, and commit SHA.
- Workload definition, seed(s), sample count, warm-up policy, and raw per-run values.
- Median, mean, standard deviation, min/max, and 95% confidence interval where statistically appropriate.
- Baseline and AegisMem measured under identical conditions.
- Measurement overhead and any excluded runs with explicit reasons.
- A machine-readable CSV/JSON artifact and a plotting script that regenerates each figure.

For Monte Carlo fault campaigns, publish the fault model, distributions, parameter ranges, random seed, number of trials, confidence intervals, and all failure traces. A 100% success rate in a finite sample is not proof of universal reliability.

## 3. Evidence classification

Every result in README, reports, plots, and hosted demos must carry one of these labels:

1. **Analytical estimate** — derived from equations/datasheets; assumptions visible.
2. **Host model result** — produced by the software model on a workstation.
3. **Compiled-core simulation** — produced by the compiled C implementation using a simulated HAL.
4. **Virtual-platform result** — produced by executable target firmware on Renode or another documented virtual platform.
5. **Target-build evidence** — target binary compiles/links for a specified MCU/toolchain; does not prove runtime hardware behavior.
6. **Hardware measurement** — measured on identified physical hardware with instrument, calibration/context, raw data, and repeatability details.

Never mix these categories in one headline metric.

## 4. Proposed AegisMem verification ladder

| Gate | Required artifact | Exit condition |
|---|---|---|
| G0 — Baseline capture | Immutable commit SHA, source inventory, existing test logs and known-issue register | Reproduction instructions work from a clean checkout |
| G1 — Host correctness | C/Python unit tests, sanitizers, static analysis, format invariants | No unexplained failures; all known defects tracked |
| G2 — Persistent storage model | NOR/FRAM models, physical geometry tests, byte/operation cut scheduler | Invariants hold across every modeled persistent mutation cut |
| G3 — Cold-boot recovery | Reconstruct a fresh controller after every cut using only retained NVM | No recovery decision depends on pre-reset RAM |
| G4 — Differential and adversarial tests | C/Python trace parity, property tests, fuzz targets, corruption injection | Same input trace produces equivalent defined behavior; no crashes/undefined behavior |
| G5 — Statistical experiments | Reproducible workloads, baselines, raw datasets, confidence intervals and plots | Results regenerate from a pinned commit and documented command |
| G6 — Virtual MCU | Target firmware, exact MCU/peripheral model, Renode scripts and CI | Executable target binary passes documented virtual-board scenarios |
| G7 — Hardware-in-the-loop | Board, NOR, FRAM, power-cut rig, logic analyzer/current measurement, calibration and raw logs | Physical claims are supported by repeatable measured evidence |
| G8 — Research release | Design rationale, threat/fault model, limitations, traceability, reproducibility package | Independent reader can reproduce the reported evidence |

## 5. Research integrity and novelty

AegisMem should not claim that SECDED, CRC, TMR, copy-on-write, bad-block retirement, or wear leveling are individually novel. They are established techniques.

Potential contribution lies in a rigorously specified combination and evaluation for autonomous recovery from permanent memory faults under constrained MCU resources, particularly:
- A cold-boot-safe relocation transaction whose authority resides entirely in persistent media.
- A fault model that distinguishes transient bit errors, permanent stuck-at faults, erase/program failures, metadata corruption, and power interruption.
- A transparent evidence pipeline comparing recovery policies under identical seeded fault traces.
- A safe-degradation policy with explicit service guarantees and failure boundaries.
- A resource budget that quantifies RAM, flash, FRAM, latency, energy and endurance trade-offs.

These are research hypotheses until the implementation, comparison baselines, and experiments demonstrate them.

## 6. Source list

- littlefs project and design/specification: https://github.com/littlefs-project/littlefs
- Zephyr project: https://github.com/zephyrproject-rtos/zephyr
- Zephyr security and quality overview: https://github.com/zephyrproject-rtos/zephyr/blob/main/doc/security/security-overview.rst
- Zephyr benchmarking framework: https://testing.zephyrproject.org/doc/safety/develop/test/benchmark.html
- MCUboot documentation: https://docs.mcuboot.com/
- Renode: https://github.com/renode/renode
- Renode testing: https://github.com/renode/renode-docs/blob/master/source/introduction/testing.md
- SHiFT source: https://github.com/RiS3-Lab/SHiFT
- SHiFT, USENIX Security 2024: https://www.usenix.org/conference/usenixsecurity24/presentation/mera
