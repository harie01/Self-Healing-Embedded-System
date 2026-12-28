# AegisMem

**Self-healing embedded memory prototype**
EC-02 ? Detect memory faults, preserve a trusted copy, relocate affected tasks, and retain critical telemetry where recovery resources permit.

AegisMem combines a portable C99 recovery engine, a physical-storage abstraction, an STM32L432KC firmware target, a four-layer KiCad Rev A board, and reproducible host-side fault experiments.

> **Project status:** Target firmware cross-builds and host/integration tests exist. The board has not been fabricated or physically validated. This is not yet a production-ready self-healing controller.

## Project map

| Area | Location |
|---|---|
| Recovery engine, ECC and journal | [c_core/](c_core/) |
| MCU drivers, STM32L432 startup and linker | [firmware/](firmware/) |
| Editable KiCad schematic and PCB | [hardware/kicad/aegismem-rev-a/](hardware/kicad/aegismem-rev-a/) |
| Host model and teaching simulator | [challenge_model/](challenge_model/) and [simulator/](simulator/) |
| Tests and verification runner | [tests/](tests/) and [scripts/run_all_tests.py](scripts/run_all_tests.py) |
| Physical HIL procedure and runner | [tools/hil/](tools/hil/) |
| Experiment source, raw data and plots | [experiments/](experiments/) and [results/](results/) |
| Architecture | [docs/architecture.md](docs/architecture.md) |
| Hardware porting | [docs/board-portability.md](docs/board-portability.md) |
| First-boot provisioning | [docs/first-boot-provisioning.md](docs/first-boot-provisioning.md) |
| Release gates | [docs/release-readiness.md](docs/release-readiness.md) |
| Datasheet verification | [docs/hardware/datasheet-verification.md](docs/hardware/datasheet-verification.md) |

## Architecture

~~~text
Application tasks
      |
      v
C99 recovery engine
  | ECC / CRC validation
  | fault classification and quarantine
  | backup verification
  | spare selection and relocation
  | priority-aware degradation
      |
      v
Storage operations interface
      |                         |
      v                         v
Host NOR/FRAM model       Physical storage adapter
                                  |
                    +-------------+-------------+
                    |                           |
                    v                           v
              SPI NOR Flash                SPI FRAM journal
              task blocks                  persistent metadata

STM32L432 board HAL: SPI, GPIO, SysTick, UART and watchdog supervisor
~~~

The engine is separated from MCU registers. The current physical backend is specifically for W25Q16JV-compatible SPI NOR and MB85RS64V SPI FRAM. Porting to another MCU requires a new board HAL, startup/linker setup and peripheral validation.

## Recovery sequence

1. Read the active task block.
2. Check SECDED ECC and CRC32C.
3. If a fault is detected, verify the persistent backup.
4. Persist the quarantine decision in the FRAM journal.
5. Erase and program a spare NOR sector.
6. Read back and verify the relocated record.
7. Commit the new mapping.
8. Continue critical tasks or enter a documented degraded/safe state.

CRC32C and SHA-256 detect accidental corruption or identify content; they do not authenticate data or protect against malicious modification.

## Rev A hardware

The Rev A design is an 80 mm ? 60 mm four-layer PCB built around:

- STM32L432KC MCU.
- W25Q16JV-compatible 2-MiB SPI NOR.
- MB85RS64V 8-KiB SPI FRAM.
- TPS3823 reset/watchdog supervisor.
- UART, SWD, status LEDs, chip-select isolation links and test points.

The current firmware maps 16 dedicated 4-KiB NOR sectors to 16 logical blocks. Each record stores 256 bytes of payload plus 32 bytes of SECDED data and a 4-byte CRC32C. Six 128-byte journal slots consume 768 bytes of FRAM. This is a deliberately small demonstrator layout, not a general flash translation layer.

**Power warning:** Rev A J3 accepts regulated 3.3 V only. It is an unkeyed input and has no onboard regulator, reverse-polarity protection or input TVS. Use a current-limited supply and verify polarity. Do not apply 5 V.

Open the project in KiCad from hardware/kicad/aegismem-rev-a/aegismem-rev-a.kicad_pro.

Download the focused editable KiCad source package: [AegisMem Rev A KiCad ZIP](releases/aegismem-rev-a-kicad-source.zip).

## Build and test

Host tests:

~~~powershell
python scripts\run_all_tests.py --json-out results\data\local-verification.json
~~~

Include KiCad checks when KiCad 10 CLI is installed:

~~~powershell
python scripts\run_all_tests.py --with-kicad --json-out results\data\verification-with-kicad.json
~~~

ARM firmware build uses xPack GNU Arm Embedded GCC and Ninja. See firmware/ and docs/first-boot-provisioning.md for runtime and one-time factory images.

## Evidence

The repository contains deterministic C and Python tests, differential and physical-geometry model tests, seeded fault experiments with raw CSV/JSON and plots, ARM ELF/linker/static stack analysis generated locally, and the editable KiCad schematic/PCB/BOM/pin map.

All simulation and host-model measurements must be labelled as such. They are not MCU timing, physical power, flash endurance or hardware reliability measurements.

## Current limitations

- Physical PCB assembly, power-up, SWD flash and HIL have not been performed.
- The STM32L432 target is the only implemented MCU target; other boards need ports.
- The internal .golden_core section is an 80-byte integrity anchor, not an executable recovery bootloader. The current recovery data block is separately stored in reserved NOR sector 0 and protected by a firmware-level write guard, not hardware write protection.
- First-boot provisioning is explicit and destructive; the normal runtime image fails closed on blank/corrupt media.
- Exact orderable component suffixes and PCB fabrication capability require confirmation.
- KiCad reports contain configured exclusions; zero reported violations do not equal complete design sign-off.

See docs/release-readiness.md for the evidence boundary and remaining release gates.

## Repository

[GitHub ? Self-Healing-Embedded-System](https://github.com/harie01/Self-Healing-Embedded-System/tree/challenge)

Work is maintained on challenge. Do not treat a target build or a zero-violation CAD report as physical validation.
