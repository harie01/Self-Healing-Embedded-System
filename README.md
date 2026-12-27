# AegisMem — Research & Engineering Challenge

> **Branch:** `challenge` · **Track:** self-healing embedded memory · **Status:** active prototype and verification programme  
> **Scope:** persistent data recovery, fault diagnosis, transactional relocation, fault-injection simulation and reproducible evaluation.

AegisMem explores how a resource-constrained embedded system can detect damaged non-volatile memory, preserve a trusted copy, move data to a verified spare region, and recover its allocation state after an interrupted operation.

This branch is the engineering and research track. It is deliberately stricter than a demo: every result must be reproducible, every hardware assumption must name its source, and simulated evidence must never be presented as physical validation.

## Start here

- **Understand the idea:** [Architecture](docs/architecture.md)
- **Understand the risks:** [Threat model](docs/threat-model.md)
- **See what is verified:** [Verification matrix](docs/verification-matrix.md)
- **See open defects:** [Known issues and evidence ledger](docs/known-issues.md)
- **Reproduce the reference model:** [Challenge model guide](challenge_model/README.md)
- **Research methods:** [Benchmark and research methodology](docs/research-benchmark-methodology.md)
- **Engineering validation plan:** [Validation plan](docs/challenge-validation-plan.md)

## Why this matters

Think of a library with one master catalogue and several copies of important books. If one shelf collapses, the librarian should not rewrite the catalogue from memory. They should verify a trusted copy, move it to a sound shelf, check the moved copy, and only then update the catalogue. If power fails halfway through, the next librarian must be able to determine which catalogue entry is safe.

That is the central AegisMem problem:

1. **Detect** corruption or an unavailable memory region.
2. **Diagnose** the fault without destroying the only recoverable copy.
3. **Preserve** a verified backup and a durable recovery intent.
4. **Relocate** data to a spare region using write–readback–verify.
5. **Commit** the new mapping only after the destination is verified.
6. **Recover** deterministically after reset, or fail closed when no trustworthy state remains.

## Current architecture

```text
Application / workload
        |
        v
Fault monitor + recovery state machine
        |
        +---- Integrity: SECDED + CRC32C (+ SHA-256 identity in reference model)
        |
        +---- Recovery policy: preserve -> reserve -> copy -> verify -> commit
        |
        +---- Persistent mapping journal (FRAM model)
        |
        v
Storage abstraction
   +------------------+------------------+
   | NOR flash model  | FRAM journal     |
   | page/sector rules| replicated slots |
   +------------------+------------------+
        |
        v
Fault scheduler: bit flips, stuck-at, wear, torn program/erase, power loss
```

The diagram describes the intended layered design. The production C engine currently uses an in-memory simulated HAL; it is not yet a physical SPI driver or a complete MCU firmware.

## Evidence status — read before quoting numbers

| Evidence class | Meaning | Current status |
|---|---|---|
| Analytical | Calculated from explicit equations and datasheet parameters | Some design estimates exist; assumptions need per-result traceability |
| Python reference model | Host-side model of NOR/FRAM crash consistency | Implemented; tests and edge cases are being strengthened |
| Compiled C simulation | C99 engine running against simulated HAL | Existing experiment artifacts exist; baseline claims are under revalidation |
| Virtual platform | Executable target firmware running in Renode/QEMU | Not yet established |
| Target build | Firmware compiled and linked for a named MCU | Not yet established |
| Hardware measurement | Physical board, instrument, calibration/context and raw data | Not yet established |

### Original engineering figures

These diagrams are authored for this challenge branch. They are source-controlled SVGs, not screenshots or inherited plots from the original branch.

![AegisMem system architecture](docs/figures/aegismem-architecture.svg)

![Transactional recovery sequence](docs/figures/transactional-recovery.svg)

Legacy plots from the original branch are intentionally not presented as evidence for the revised recovery design. New result figures will be generated only from reproducible scripts and retained raw data, with the source commit, configuration, random seed, sample count and uncertainty recorded.

### Verification snapshot

| Layer | Latest observed result | Interpretation |
|---|---|---|
| Python crash-consistency model | 13 tests passed on commit `d82f9c7` | Reference-model test suite passed on that revision |
| C99 engine | 16 passed, 1 failed on commit `d82f9c7` | One backup-corruption test used a stuck-at polarity that could be a no-op for the seeded data |
| Follow-up correction | Deterministic corruption injection committed after that run | Not yet executed in a local build; no green result is claimed |
| Physical hardware | Not tested | No board-level reliability, latency, energy or endurance claim |

The failure and correction are documented explicitly. Hosted Actions are not required to reproduce the tests; use the commands below on a local Linux/WSL toolchain. Do not treat the follow-up correction as verified until the full local build completes successfully.

## Repository map

| Path | Purpose |
|---|---|
| `c_core/` | Deterministic C99 engine, ECC, journal and simulated HAL |
| `challenge_model/` | Independent host-side persistent-storage/crash-consistency reference model |
| `tests/` | C engine, Python simulator and reference-model tests |
| `experiments/` | Compiled-core experiment and plotting harness |
| `simulator/` | Beginner-facing interactive teaching simulator |
| `hardware/` | Current hardware concept, BOM and schematic illustration |
| `results/` | Historical raw data, logs, summaries and plots |
| `docs/` | Architecture, research, threat model, verification and evidence |
| `.github/workflows/` | Automated challenge-branch validation |

## Reproduce the current reference-model tests

Requirements: Python 3.10+; no third-party package is required for the reference model tests.

```bash
python -m unittest discover -s tests -p "test_challenge_model.py" -v
```

Run the existing C build and tests on a supported Linux/WSL environment:

```bash
./build.sh
python -m unittest discover -s tests -v
```

Run the existing compiled-C experiment harness only after building its shared library:

```bash
python experiments/run_experiments.py
```

**Important:** the legacy experiment harness and C simulator are under audit. Do not interpret a successful run as proof of real cold-power-cycle behavior or physical NOR/FRAM behavior. See [known issues](docs/known-issues.md).

## Engineering invariants

These are design requirements, not claims that every current implementation layer already satisfies them.

- Never overwrite the only known-good copy.
- Never execute a destructive probe against live data unless a separately verified recovery copy and durable intent exist.
- Never switch the active mapping before destination readback and integrity verification.
- After a power cut, boot must select one unambiguous committed state or enter a safe, explicit failure mode.
- A single corrupted replica must not override a valid quorum; no quorum must fail closed.
- Persistent storage models must enforce the target device's actual geometry and programming constraints.
- Recovery metadata must survive controller-SRAM loss; RAM references are caches, not authorities.
- Fault injection must be deterministic, seedable and logged.
- CRC detects accidental corruption; SHA-256 identifies content; neither alone authenticates an adversarial writer. Use a MAC or signature when authenticity is in scope.
- Data relocation and executable firmware relocation are separate problems. No claim of arbitrary code relocation is made.

## Research references

We study established methods rather than claiming equivalence or certification:

- [littlefs](https://github.com/littlefs-project/littlefs) — copy-on-write metadata, power-loss testing and bounded-memory flash storage.
- [Zephyr](https://github.com/zephyrproject-rtos/zephyr) — hardware abstraction, flash maps, test automation and CI discipline.
- [MCUboot design](https://docs.mcuboot.com/design.html) — persistent boot-state transitions, interrupted swap recovery and rollback.
- [Renode](https://github.com/renode/renode) — virtual-platform testing once a concrete target firmware exists.
- [SHiFT (USENIX Security 2024)](https://github.com/RiS3-Lab/SHiFT) — embedded firmware fuzzing research.

Hardware assumptions must be checked against the exact component and datasheet revision. The current concept references [Winbond W25Q16JV](https://www.winbond.com/hq/product/code-storage-flash-memory/serial-nor-flash/?__locale=en) and [MB85RS64V FRAM](https://www.fujitsu.com/uk/Images/MB85RS64V.pdf); the reference model is an abstraction, not a silicon-accurate electrical model.

## Development rules for this branch

1. Work only on `challenge`; do not rewrite or force-update `main`.
2. Make small, reviewable commits with tests.
3. Record defects before claiming they are fixed.
4. Preserve raw experiment outputs and exact reproduction commands.
5. Require tests for every recovery-state transition and persistent mutation boundary.
6. Label unverified hardware, timing, energy and reliability claims explicitly.
7. Prefer simple, inspectable recovery protocols over clever but unprovable mechanisms.

## Research question

**Can a small embedded controller preserve service continuity when memory regions fail permanently and power can disappear during recovery—without trusting volatile state or sacrificing the last verified copy?**

The challenge branch exists to answer that question with code, experiments and evidence.
