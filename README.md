# AegisMem — self-healing embedded memory prototype

AegisMem is an open-source engineering prototype for **EC-02: Self-Healing Embedded Systems When Memory Hardware Fails Permanently**.

The goal is simple: when a memory block becomes unreliable, the system should detect it, preserve a trusted copy, move the task to a verified spare, remember what happened across reset, and keep critical telemetry/control alive when non-critical work must be shed.

> **Important:** The current implementation is a tested host-side C99/Python simulation. It is not yet target firmware, a PCB, or physical proof of the EC-02 power and reliability requirements.

## What is implemented

- C99 recovery engine with fixed-size memory and no heap allocation.
- Hamming(72,64) SECDED per 64-bit word plus CRC32C per block.
- Persistent backup-first recovery; live data is not overwritten by a checkerboard probe.
- Three FRAM journal replicas with two alternating slots per replica and exact 2-of-3 quorum.
- Transaction order: **verify backup → quarantine old block → write/verify spare → commit new mapping**.
- Cold-boot reconstruction over a caller-owned simulated NVM image.
- Priority-aware degradation: optional and important tasks can be shed without killing critical telemetry.
- Golden-Core safe-mode behavior when no normal spare remains.
- Deterministic stuck-at, transient, wear, torn-write, journal-corruption, and power-cut injection.
- Independent Python NOR/FRAM crash-consistency model.
- Reproducible experiment harness with retained raw CSV, JSON, logs, and plots.

## Start here

| Read | Purpose |
|---|---|
| [EC-02 acceptance report](docs/ec02-acceptance-report.md) | Requirement traceability, audit findings, acceptance boundary, and limitations |
| [Architecture](docs/architecture.md) | Recovery state machine and trust boundaries |
| [Known issues](docs/known-issues.md) | Open defects and evidence ledger |
| [Verification matrix](docs/verification-matrix.md) | Test and acceptance gates |
| [Hardware concept](hardware/hardware-architecture.md) | Proposed COTS architecture and unverified hardware plan |
| [Image sources](docs/hardware-images/SOURCES.md) | Attribution for reference component photographs |

## How recovery works

```text
active task block
       |
       v
SECDED / CRC / read-failure detection
       |
       v
verify persistent backup
   | invalid                         | valid
   v                                 v
shed optional task or           persist quarantine
fail closed for critical              |
                                      v
                             erase/program spare
                                      |
                                      v
                              read back and verify
                                      |
                                      v
                            commit new active mapping
                                      |
                                      v
                             continue or degrade safely
```

The recovery engine never treats controller RAM as the only recovery authority. The simulated journal is the durable authority in the host model. CRC32C and SHA-256 are integrity/content mechanisms; they are **not** authentication.

## Verified local results

These results were executed locally on the `challenge` branch and retained in `results/logs/`.

| Gate | Result |
|---|---:|
| Strict C99 build with `-Wall -Wextra -Werror -pedantic -Wshadow -Wconversion` | Passed |
| C unit/integration tests | **21 passed, 0 failed** |
| C AddressSanitizer + UndefinedBehaviorSanitizer | **21 passed, 0 failed** |
| Python reference model and simulator tests | **42 passed, 0 failed** |
| Compiled C experiment harness | Completed successfully |
| C line coverage from `build.sh` | 89.85% of 877 lines |
| `sizeof(aegis_engine_t)` | 20,032 bytes in host build |
| Fault-map size | 112 bytes |
| Telemetry packet | 20 bytes |
| Physical hardware validation | Not performed |
| Named MCU target firmware | Not built |

Run the same gates:

```bash
./build.sh
python3 -m unittest discover -s tests -v
make analyze
python3 experiments/run_experiments.py
```

### Simulated evidence, not physical evidence

The latest deterministic experiment run contains 3,600 cascading-fault trials, 300 power-cut trials, 400 journal-corruption trials, and 50 wear-out trials. The results are useful for comparing algorithms and finding regressions, but they do **not** prove real power consumption, SPI timing, flash endurance, brownout behavior, radiation tolerance, or field reliability.

![Simulated survival comparison](results/plots/survival_vs_faults.png)

![Simulated power-loss integrity](results/plots/power_loss_integrity.png)

The raw inputs and generated summaries are available in [results/SUMMARY.md](results/SUMMARY.md), [results/data](results/data), and [results/logs/experiment_run.log](results/logs/experiment_run.log).

## Proposed hardware architecture

The proposed COTS design uses an STM32L432KC-class MCU, external SPI NOR for task storage, MB85RS64V SPI FRAM for journal metadata, and a TPS3823 supervisor/watchdog. These are design references, not purchased or validated hardware.

### Reference component images

| Component | Role | Reference image | Authoritative source |
|---|---|---|---|
| STM32L432KC / NUCLEO-L432KC | MCU and bench platform | ![NUCLEO-L432KC](docs/hardware-images/nucleo-l432kc.jpg) | [ST product page](https://www.st.com/en/microcontrollers-microprocessors/stm32l432kc.html) |
| Winbond W25Q16JV | External SPI NOR task storage | ![W25Q16JV](docs/hardware-images/w25q16jv.jpg) | [Winbond QSPI NOR family](https://www.winbond.com/hq/product/code-storage-flash-memory/serial-nor-flash/?__locale=en) |
| Fujitsu MB85RS64V | Persistent journal metadata | ![MB85RS64V](docs/hardware-images/mb85rs64v.jpg) | [MB85RS64V datasheet reference](https://www.fujitsu.com/uk/Images/MB85RS64V.pdf) |
| Texas Instruments TPS3823 | Reset and watchdog supervision | ![TPS3823](docs/hardware-images/tps3823.jpg) | [TI TPS3823 product page](https://www.ti.com/product/TPS3823) |

The images are reference photographs from distributor/product listings. They do not prove stock, electrical compatibility, assembly, or testing. The exact part suffix, package, voltage, pinout, and datasheet revision must be checked before procurement or PCB release.

The manufacturer sources currently document that the STM32L432 family provides an 80 MHz Cortex-M4, up to 256 KB Flash, 64 KB SRAM, MPU, BOR, and low-power modes; TI documents the TPS3823 as a 1.6-second watchdog/reset supervisor. The NOR and FRAM geometry and timing must still be implemented and verified in the C HAL before software results are mapped to silicon behavior.

## Open engineering work

The highest-value next steps are:

1. Replace the logical C storage HAL with a geometry-accurate W25Q-compatible model: 4 KiB erase sectors, 256-byte page programs, 1-to-0 programming, erase-before-program, busy/status timing, and operation-level power cuts.
2. Add seeded C/Python differential testing using identical fault traces and compare every state transition.
3. Add a named STM32 target build, linker/startup layout, protected recovery region, real SPI drivers, watchdog/BOR integration, and a target telemetry path.
4. Create an editable KiCad project and verify every connection against pinned datasheets.
5. Build a hardware-in-the-loop test fixture for power interruption, reset, current, SPI timing, and recovery latency.
6. Add persistent soft-error counters and a target-specific policy for distinguishing transient correction from permanent isolation. The current host engine is intentionally conservative and may quarantine a block after a corrected single-bit event.
7. Add authenticated update/state provenance if hostile modification or rollback is in scope. CRC32C and SHA-256 alone are insufficient.

## Honest acceptance boundary

| Capability | Current status |
|---|---|
| Permanent-fault relocation in host simulation | Implemented and tested |
| Cold boot after simulated interrupted relocation | Implemented and tested |
| Priority-aware degraded operation | Implemented and tested |
| TMR journal quorum behavior | Implemented and tested in host model |
| W25Q16JV electrical behavior | Not implemented in C HAL |
| STM32 firmware | Not implemented |
| Renode/QEMU execution | Not established |
| Editable KiCad design | Not available |
| Measured <=2 W node power | Not measured |
| Physical power-cut recovery | Not tested |
| Long-term endurance/reliability | Not demonstrated |

No claim of 100% reliability or physical self-healing is made.

## Branch and contribution discipline

All current engineering work is on `challenge`. The `main` branch is not modified by this work. Every result should be reproducible from a clean checkout, tied to a commit, and labeled as analytical, simulated, target-built, or physically measured.
