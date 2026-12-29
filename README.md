# AegisMem

**Embedded memory integrity, fault containment and recovery**

AegisMem is an embedded-systems prototype that detects corrupted persistent data, validates a trusted recovery source, records recovery decisions, quarantines an affected logical block, and relocates recoverable data to a verified spare. When safe recovery is not possible, it fails closed instead of silently continuing with untrusted state.

It combines a portable C99 recovery engine, STM32L432KC firmware and storage drivers, a NUCLEO-L432KC carrier design in KiCad, reproducible fault campaigns and host-side virtual hardware tests.

## AegisMem web app

The React + TypeScript + Vite web app is maintained in [web/](web/README.md). It includes a native browser STEP viewer for the current AegisMem carrier assembly (the separate NUCLEO-L432KC module is not included), project/evidence manifests, and separate hardware, simulation-evidence, validation and source views.

For Vercel, connect this repository, set the production branch to `challenge`, and set **Root Directory** to `web`. Use `npm install`, `npm run build`, and `dist` as the output directory. The console has its own [GitHub Actions build](.github/workflows/web-console.yml). The browser simulator remains a feasibility harness; the console does not claim full interactive C-engine simulation or physical hardware validation.

> **Evidence boundary:** Core logic, host driver integration, model-driven virtual SPI tests, an ARM target build and KiCad ERC/DRC checks have been exercised. The carrier PCB has not been physically assembled or electrically validated. Virtual HIL is not physical HIL. Runtime stack watermarking has not been measured on a physical MCU.

## Local interactive simulation workstation

A Tkinter desktop GUI is available for running the actual C99 engine on your PC. It compiles the shared C engine, exposes controlled transient/stuck-at/power-cut scenarios, shows the live 16-block allocation/state and engine counters, and runs the reproducible 4,940-case fault campaign with JSON/CSV export.

Run from the repository root on Windows PowerShell:

~~~powershell
python tools\\lab\\aegismem_lab.py
~~~

Requirements: Python 3.10+, Tkinter and GCC (MSYS2 UCRT64 GCC on Windows). See [Local Engineering Lab](tools/lab/README.md) for setup and the exact simulation/evidence boundary. This is host execution of the C engine and digital storage model, not MCU instruction-set emulation, analog SPICE, or physical hardware testing.

## At a glance

| Item | Current design |
|---|---|
| MCU | STM32L432KC / NUCLEO-L432KC |
| Firmware | C99 core; ARM Cortex-M4 target |
| External NOR | W25Q16RVCNJM, 16 Mbit (2 MiB) |
| Journal FRAM | MB85RS64T, 64 Kbit (8 KiB) |
| Supervisor | TPS3828-33 |
| Carrier PCB | Rev B2-J, 2 layers, 62.1 × 48.1 mm |
| CAD | KiCad 10 |
| Verification | Host tests, virtual SPI HIL, seeded campaigns, ARM build, KiCad ERC/DRC |
| Circuit simulation | ngspice B2-J rail, brownout/reset, WDI, watchdog, SPI edge and MISO-contention matrix |
| Physical status | Not assembled or physically validated |

## Problem and methodology

Persistent embedded data must remain internally consistent across faults and interrupted writes. AegisMem explores a bounded recovery policy:

1. Detect integrity faults using ECC and CRC checks.
2. Verify the recovery copy before using it.
3. Persist recovery intent and state in FRAM.
4. Quarantine the affected logical block.
5. Relocate data to a spare NOR block and verify the result.
6. Continue in a defined degraded mode where safe.
7. Fail closed when no safe recovery path remains.

AegisMem is not a self-repairing memory chip, an AI-based repair system or a universal MCU-flash repair mechanism. Its firmware manages an external storage region.

## System architecture

![AegisMem architecture](docs/figures/aegismem-architecture.svg)

~~~text
Application / managed data
          |
          v
+-----------------------------+
| Portable C99 recovery engine|
| ECC / CRC validation        |
| Fault classification        |
| Backup verification         |
| Quarantine and relocation   |
| Fail-closed policy          |
+--------------+--------------+
               |
       Storage interface
               |
       +-------+--------+
       |                |
       v                v
 Host NOR/FRAM      STM32 physical adapter
 model                    |
                     SPI / GPIO / UART
                          |
                 +--------+---------+
                 |                  |
                 v                  v
             SPI NOR             SPI FRAM
           data blocks         recovery journal
~~~

![Transactional recovery sequence](docs/figures/transactional-recovery.svg)

The journal format is version 3: six 192-byte alternating FRAM slots (1,152 bytes total, 14.06% of the 8-KiB FRAM) carry the recovery map and 16 saturating 32-bit erase-intent counters. The allocator refuses spare/reclaimed sectors at or above the selected W25Q16RV minimum 100,000 program/erase-cycle threshold. Runtime erase intents are journaled before NOR erase. A power cut after that metadata commit but before erase may conservatively over-count one attempted erase; it must never under-count an erase that may have started. Version-1 and version-2 journal media are not migrated in place; existing provisioned media must be factory-reprovisioned before using this unassembled prototype revision. A deployed product requires transactional format migration. No physical board has been provisioned or deployed.

The 80-byte Golden Core is an integrity anchor, not an executable bootloader. The project does not claim to repair arbitrary internal MCU flash.

## Hardware

The AegisMem carrier is intended to plug into a separate NUCLEO-L432KC. The NUCLEO supplies the MCU, ST-LINK/debug interface and USB connectivity; the carrier adds external memory and supervision. The product name is AegisMem; B2-J is the current engineering revision, not part of the product name.

**Board:** 62.1 × 48.1 mm · 2 copper layers · 31 footprints

### PCB design files and 3D model

The current editable design is engineering revision B2-J. The release directory contains the regenerated carrier-only STEP assembly, board-layer PDF, Gerbers, drill files, placement data and verification reports from the current AegisMem-branded sources. The release package passed KiCad 10.0.6 ERC/DRC, schematic/PCB parity, 16/16 NUCLEO connector pin-map checks, STEP connector placement checks and checksum verification on 2026-12-29. This is CAD/export verification, not physical validation or fabrication sign-off. J1/J2 are female mating sockets; the separate NUCLEO-L432KC module is not included in the carrier-only STEP assembly.

### KiCad sources and evidence

- [KiCad project](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/aegismem-nucleo-carrier.kicad_pro)
- [PCB layout](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/aegismem-nucleo-carrier.kicad_pcb)
- [Schematic](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/aegismem-nucleo-carrier.kicad_sch)
- [BOM](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/bom.csv)
- [Hardware design notes](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/README.md)
- [ERC report](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/release/final-erc.rpt)
- [DRC report](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/release/final-drc.rpt)
- [Carrier-only assembly STEP](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/release/assembly.step)
- [Board-layer PDF](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/release/board-layers.pdf)

STEP exports are CAD representations, not proof of physical mating, assembly tolerances or electrical operation. Verify the exact NUCLEO revision and solder-bridge configuration before fabrication or connection.

| Component | Role |
|---|---|
| STM32L432KC | Runs recovery engine and controls memory |
| W25Q16RVCNJM SPI NOR | Managed persistent data blocks |
| MB85RS64T SPI FRAM | Persistent recovery metadata |
| TPS3828-33 | Reset/watchdog supervision |
| J1/J2 carrier sockets | NUCLEO connection |

NOR and FRAM share SPI signals and use separate chip-select signals. Rev A, Rev B2-I and earlier directories are retained as historical revisions. Rev B2-J is the current carrier reference. Do not mix older BOMs, renders or reports with this revision.

## Firmware and repository layout

| Directory | Responsibility |
|---|---|
| c_core/ | Portable C99 ECC, journal, recovery engine and storage abstractions |
| firmware/ | STM32 startup, board profiles, physical adapter and device drivers |
| tests/ | C and Python regression tests |
| challenge_model/ | Host-side challenge model |
| simulator/ | Teaching and experiment simulator |
| simulation/wasm-feasibility/ | Experimental WebAssembly build of the real C core with native parity and browser smoke tests; not a full dashboard or MCU emulator |
| simulation/spice/ | Datasheet-bounded ngspice testbenches mapped to the B2-J KiCad release netlist |
| tools/hil/ | HIL procedure, mock runner and virtual SPI-board harness |
| experiments/ | Reproducible benchmark and campaign drivers |
| hardware/kicad/ | KiCad projects, schematics, PCB layouts, renders and exports |
| results/ | Raw data, summaries, plots, firmware and verification artifacts |
| docs/ | Architecture, methodology, design decisions and presentation material |
| site/, demo/ | Presentation/demo assets |

## Implemented recovery-policy improvement

The C recovery engine now separates **correctable transient evidence** from **permanent storage failure**.

- SECDED single-bit correction is accepted as a transient/suspect event only if the block-level CRC32C also agrees.
- The active block is durably marked `BLOCK_SUSPECT` before a spare is erased.
- Recovery copies from the validated persistent backup, not from an untrusted active source.
- The spare is committed to the task map only after erase, program and readback verification.
- The retired source remains SUSPECT (not DEAD), is excluded from future allocation and keeps the system in degraded state.
- Cold boot resumes an interrupted SUSPECT scrub from the persistent journal.
- Permanent ECC/CRC/storage failures retain the permanent quarantine path.

Two new C regressions cover correctable-bit scrub semantics and power-cut recovery during the scrub. The full core suite now contains 36 tests.

This is a firmware recovery policy, not a claim that every corrected bit error is physically transient. A weak cell can also produce a correctable error; AegisMem conservatively retires the source from active use as SUSPECT. Physical device behaviour remains unmeasured.

## Verification status

Latest completed CI evidence for the corrected test runner: [run #139](https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52441490851), source commit `6ba4ab0095c5ca8480f685765842fa1bd8361aa13781b270c35616d43d2f9c90`. Both validation and target-build jobs passed. Subsequent commits update documentation only and do not change executable sources. This is software/target-build evidence, not physical board qualification:

| Evidence | Result | Interpretation |
|---|---:|---|
| H-03 full pin-map check | Skipped when legacy XML netlist is unavailable; firmware pin constants only are partial evidence | Full net-to-pad validation not claimed |
| Strict C99 core tests | 34/34 passed; ASan/UBSan 34/34 | Core logic regression and host sanitizers |
| Python regression suite | 51 tests, 1 skipped in CI run #139 | Host test / simulation; local Windows skip count differed |
| Model-driven virtual SPI HIL | 29 checks passed in local Windows run | Actual drivers/adapter exercised against stateful software device models |
| ARM firmware build | Passed in CI run #139 | STM32L432KC cross-compiled with GNU Arm Embedded GCC 14.2.1; `.text` 12,468 B, `.bss` 28 B, `.golden_core` 80 B; no heap symbols |
| Rev B2-J ERC | 0 errors, 0 warnings | Schematic rule check |
| Rev B2-J NUCLEO connector map | 16/16 assignments passed | KiCad `pcbnew` check against ST UM1956 Rev 6 |
| Rev B2-J DRC | 0 violations, 0 unconnected pads, 0 footprint errors | PCB rule check under recorded configuration |
| M3 sequential campaign | 4,800 trials / 48 groups | Seeded software campaign, not physical reliability testing |
| M3 summary/CSV reconciliation | 0 mismatches | Reporting consistency |
| M3 silent corruption | 0 observed | Within tested campaign only |
| M3 k=1–9 | 100% survival | Within tested campaign only |
| M3 k=10–16 | 100% explicit fail-closed | Within tested campaign only |

### Virtual SPI HIL coverage

The virtual SPI harness compiles and exercises the actual NOR driver, FRAM driver, physical-storage adapter and recovery components against stateful host-side SPI models. Checks include device identification, read/write, page and erase behaviour, record serialization, Golden Core write protection, FRAM journal operations, interrupted NOR programming, stuck-BUSY timeout, transport errors and recovery after injected faults.

This is virtual HIL, not electrical HIL. It cannot prove signal integrity, real flash timing, power-rail behaviour, brownout response, physical watchdog wiring or connector mating.

### Benchmarks and raw data

- [M2 report](results/m2/REPORT.md) · [summary](results/m2/summary.json) · [raw trials](results/m2/raw_trials.csv)
- [M2 extended 1,800-trial report](results/m2/extended_1800/REPORT.md)
- [M3 current-library summary](results/m3_current_library/summary.json) · [raw trials](results/m3_current_library/raw_trials.csv)
- [M3 current-source campaign audit](docs/audit/m3-sequential-fault-campaign-2026-12-29.md) · [M2 + M3 current-source evidence bundle](https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52481230857/artifacts/18127188990)
- [Watchdog progress-gate audit](docs/audit/watchdog-progress-gate-2026-12-29.md)
- [Performance and hardware-gate review](docs/audit/performance-optimization-and-hardware-gates-2026-12-29.md)
- [Benchmark methodology](docs/research-benchmark-methodology.md)
- [Recovery benchmark notes](docs/benchmark-recovery.md)
- [Final benchmark summary](docs/final-benchmark-summary.md)
- [Existing plots](results/plots/)

Interpret each plot with its associated dataset and experiment notes. Older plots must not be represented as plots from the latest M3 campaign.

### ARM build and stack analysis

Latest target build: [CI run #52481230857](https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52481230857), commit `066bf69dd2fb`. GNU Arm Embedded cross-build, linker/ELF checks, no-heap checks and reviewed static stack-chain analysis passed.

- `aegis_engine_t`: 304 bytes (320-byte budget).
- `aegis_fault_map_t`: 176 bytes (192-byte budget).
- `.text`: 15,580 bytes; `.golden_core`: 80 bytes; `.data`: 0 bytes; `.bss`: 164 bytes.
- Main stack reservation: 8,192 bytes.
- Conservative reviewed stack path: 3,996 bytes including SysTick and 104-byte FPU frame; 4,196 bytes remain within the reservation.
- 102 compiler `.su` function records were analysed in this CI build.
- This is static cross-build evidence. Interrupt nesting beyond the reviewed model and runtime stack watermark still require physical measurement.

See [stack analysis](results/stack-analysis/README.md) and [stack function CSV](results/data/stack-usage-functions-2026-12-28.csv).

### Dated evidence

- [Virtual validation result](results/data/virtual-validation-2026-12-28.json)
- [Virtual validation suite result](results/data/virtual-validation-suite-2026-12-28.json)
- [Historical Rev B2-I verification report](docs/final-verification-report-rev-b2i.md)
- [Historical Rev B2-I hardware readiness record](docs/final-hardware-readiness-rev-b2i.md)
- [Virtual validation addendum](docs/audit/virtual-validation-addendum-2026-12-28.md)
- [Engineering handover](docs/audit/final-engineering-handover.md)

## Engineering acceptance snapshot — 2026-12-29

- Current-source M2/M3: 1,800 complete-health-cycle M2 trials plus 4,800 paired sequential-fault M3 trials. All source/library/raw-data hashes verified; zero silent-corruption observations.
- Sequential recovery: AegisMem verified task-0 recovery through nine faults in all M3 trials; at ten or more it explicitly fail-closes with telemetry retained.
- Pre-erased spare fast path: verified blank NOR spares skip erase and erase-intent commits. M2 p95 is now 42.581 ms for single-bit recovery and 81.295 ms for two critical blocks; the combined blank-spare and 2 MHz SPI changes cut the original one-fault model p95 by about 69.6%. M3 k=9 mean erase delta fell from nine to two.
- Watchdog: software WDI policy is progress-gated on meaningful persistent recovery-map changes. Physical TPS3828 timing remains unvalidated.
- Hardware: no independent physical NVM failure domains; no assembled-board power-cut or electrical HIL evidence; manufacturing approval remains open.

## Build and test

Prerequisites: Python 3.10+ and a C compiler such as GCC.

~~~powershell
python scripts\run_all_tests.py --json-out results\data\local-verification.json
~~~

The runner builds temporary test executables and executes C/Python and virtual HIL checks. Add `--with-kicad` to run ERC, DRC and schematic/PCB parity checks against the current Rev B2-J carrier. The Rev B2-J release manifest is checked on every normal test run. The ARM CMake project targets STM32L432KC; use the ARM GNU toolchain and Ninja setup documented under firmware/. A successful cross-build proves compilation/linking, not target behaviour.

The experimental WebAssembly harness can be rebuilt and checked in Windows PowerShell:

~~~powershell
powershell -ExecutionPolicy Bypass -File simulation\wasm-feasibility\build_and_verify.ps1
powershell -ExecutionPolicy Bypass -File simulation\wasm-feasibility\verify_browser.ps1
~~~

This compiles the existing portable C engine to WASM, compares its deterministic output with a native build, and runs a browser smoke test. It is a feasibility harness, not yet the interactive 16-block memory dashboard, a full MCU emulator or physical hardware validation.

Open the Rev B2-J project using its `.kicad_pro` file. Its release directory contains the current ERC/DRC reports and manufacturing exports. Re-run checks after any schematic, footprint, net, track, zone or board-outline change. The optional `--with-kicad` switch runs ERC, DRC, schematic/PCB parity and the Rev B2-J NUCLEO connector pin-map check when the KiCad Python module is available. If KiCad CLI is unavailable, the runner records the CAD checks as skipped rather than passed. To regenerate the Rev B2-J manufacturing exports and checksum manifest, run `powershell -ExecutionPolicy Bypass -File hardware/kicad/aegismem-nucleo-carrier-rev-b2j/export_rev_b2j.ps1` from the repository root.

## Engineering documents

- [System architecture](docs/system-architecture.md)
- [Feasibility and innovation research review](docs/feasibility-innovation-research-review.md)
- [Current presentation brief (provisional; organiser template still governs)](docs/presentation-brief.md)
- [Engineering methodology](docs/engineering-methodology.md)
- [Design overview](docs/design-overview.md)
- [Verification matrix](docs/verification-matrix.md)
- [Engineering acceptance report](docs/engineering-acceptance-report.md)
- [Product positioning](docs/product-positioning.md)
- [Engineering validation plan](docs/validation-plan.md)
- [Engineering stage ledger](docs/engineering-stage-ledger.md)
- [Datasheet verification](docs/hardware/datasheet-verification.md)
- [Connector pinout](docs/hardware/connector-pinout-and-expansion.md)
- [Hardware bring-up guide](docs/hardware-bring-up-guide.md)
- [Physical validation plan (Rev B2-I baseline)](docs/hardware/physical-validation-plan-rev-b2i.md)
- [Release readiness](docs/release-readiness.md)
- [Threat model](docs/threat-model.md)
- [12-slide presentation outline](docs/presentation/aegismem-12-slide-deck.md)
- [Repository file index](docs/PROJECT_FILE_INDEX.md)
- [Challenge branch verification report (2026-12-29)](docs/audit/challenge-branch-audit-2026-12-29.md)
- [M3 sequential-fault campaign audit (2026-12-29)](docs/audit/m3-sequential-fault-campaign-2026-12-29.md)
- [Watchdog progress-gate audit (2026-12-29)](docs/audit/watchdog-progress-gate-2026-12-29.md)
- [Performance and hardware-gate review (2026-12-29)](docs/audit/performance-optimization-and-hardware-gates-2026-12-29.md)

## Remaining physical validation gates

1. Assemble the carrier and inspect component orientation, solder quality and connector mating.
2. Verify NUCLEO revision, header alignment and solder-bridge configuration.
3. Perform current-limited power-up and measure 3.3 V rails.
4. Program and debug the MCU using SWD/ST-LINK.
5. Exercise real SPI NOR and FRAM devices and compare readback with the virtual model.
6. Perform controlled reset, watchdog, power-interruption and brownout tests.
7. Measure runtime stack watermark under representative workloads and interrupt nesting.
8. Review manufacturing capability, exact orderable suffixes, sourcing and assembly tolerances.

No physical results should be claimed until these gates have been performed and recorded.

## Reproducibility

- Keep raw CSV/JSON datasets beside experiment scripts and summaries.
- Record toolchain versions, board revision, firmware revision and test configuration.
- Do not overwrite historical campaign data; create a new dated run directory.
- Distinguish measured, simulated, statically analysed and planned evidence.
- Keep schematic, PCB, BOM, pin map, renders and design-rule reports together by revision.
- Treat dated reports as snapshots and rerun checks after design changes.

## Repository

[harie01 / Self-Healing-Embedded-System — challenge branch](https://github.com/harie01/Self-Healing-Embedded-System/tree/challenge)

Review the working tree before committing. Documentation completeness and clean software/CAD checks do not imply physical validation.

## Circuit-level SPICE validation

The current B2-J carrier now has a reproducible ngspice testbench tied to the committed KiCad release netlist. It covers 3.3 V rail load/source-impedance corners, TPS3828 brownout/reset timing, WDI pull-down margin, watchdog timeout bounds, 2 MHz SPI edge/loading corners and an intentional MISO-contention negative test.

Run on Windows with KiCad 10 installed, or with ngspice on PATH:

~~~powershell
python simulation\spice\verify_netlist.py
python simulation\spice\run_spice.py
python scripts\run_all_tests.py --with-spice
~~~

Raw transient vectors, plots, machine-readable summary and model limitations are written to results/spice/. The model uses behavioural supervisor/timer abstractions and stated PCB/source parasitic assumptions; it is not a transistor-level vendor model or physical hardware qualification. See simulation/spice/README.md and docs/engineering-methodology.md.
