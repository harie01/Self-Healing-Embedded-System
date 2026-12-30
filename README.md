# AegisMem

**Embedded memory integrity, fault containment and recovery.**

AegisMem is an ECE-oriented embedded prototype. Its portable C99 engine checks persistent data integrity, validates a trusted recovery copy, journals recovery intent, quarantines unsafe blocks, relocates recoverable data and fails closed when safe recovery is unavailable.

The current hardware reference is the **Rev B2-J NUCLEO-L432KC carrier**. The STM32L432KC is on a separate NUCLEO module; the carrier adds SPI NOR, SPI FRAM and reset/watchdog supervision.

## PCB preview

| Top side | Bottom side |
|---|---|
| ![AegisMem B2-J PCB top](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/renders/aegismem-b2j-top.png) | ![AegisMem B2-J PCB bottom](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/renders/aegismem-b2j-bottom.png) |

*KiCad 10 3D renders of the carrier only. The separate NUCLEO-L432KC module is not included.*

## System block diagram

![AegisMem hardware block diagram](docs/figures/aegismem-hardware-block-diagram.svg)

## Schematic and CAD

**Current electrical schematic:** [Open the KiCad schematic SVG](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/renders/schematic/aegismem-nucleo-carrier.svg) | [PDF](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/release/schematic.pdf)

- [KiCad project](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/aegismem-nucleo-carrier.kicad_pro)
- [PCB layout](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/aegismem-nucleo-carrier.kicad_pcb)
- [BOM](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/bom.csv)
- [Manufacturing/review exports](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/release/)
- [Hardware revision notes](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/README.md)

## At a glance

| Item | Current reference |
|---|---|
| MCU | STM32L432KC on separate NUCLEO-L432KC |
| External NOR | Winbond W25Q16RVCNJM, 16 Mbit / 2 MiB |
| Recovery journal | RAMXEED MB85RS64TPNF-G-AME2, 64 Kbit / 8 KiB FRAM |
| Supervisor | TI TPS3828-33, reset and watchdog |
| SPI | Shared SCK/MOSI/MISO, separate chip-selects, 2 MHz firmware profile |
| Carrier | 2 copper layers; 62.1 x 48.1 mm CAD extents; 31 footprints; 4 M2.5 NPTH mounting holes |
| CAD | KiCad 10.0.6 |
| Board status | CAD-verified candidate; NOT fabrication-ready; not assembled or physically qualified |

## Recovery method

1. Detect integrity faults using ECC and CRC checks.
2. Validate the recovery source before using it.
3. Persist recovery intent and state in FRAM.
4. Quarantine the affected logical block.
5. Relocate data to a spare NOR block and verify readback.
6. Continue in a defined degraded state where safe; otherwise fail closed.

The three logical journal replicas share one physical FRAM device. They are not independent physical failure domains. AegisMem manages an external storage region; it is not a self-repairing memory chip, AI repair system or universal MCU-flash repair mechanism.

## Innovation and trade-offs

The differentiator is the recovery protocol around the memory: persistent intent, verify-before-restore, quarantine, readback validation and explicit fail-closed states. In the tested model it contains deeper sequential faults than the dual-bank baseline, but costs more recovery time and write/erase work. It is a fault-containment design, not a latency-optimised memory driver.

## Methodology and evidence

The engineering workflow separates software, target-build, CAD and circuit-model evidence:

- **Software:** strict C99 build, unit/regression tests, deterministic seeded fault injection and paired architecture comparisons.
- **Target:** GNU Arm cross-build for STM32L432KC, ELF/linker checks and static memory/stack-budget analysis.
- **CAD:** KiCad ERC/DRC, schematic-to-PCB parity, 16 NUCLEO + 5 J7 pin-map checks, STEP placement checks and release-file SHA-256 verification.
- **Circuit models:** 17 ngspice cases covering rail/source corners, brownout/reset, WDI bias, watchdog timing, SPI edge loading and an intentional MISO-contention negative test.

### Selected benchmark results

| Evidence | Result | Interpretation |
|---|---:|---|
| M3 current-source sequential-fault campaign | 2,700 paired trials; 100 per fault depth k=1..9 across three architectures | Compiled host C-engine simulation; source/library/raw CSV hashes verified |
| AegisMem application API availability | 100% in tested k=1..9 workload | One task-0 sequential-fault schedule, not a hardware guarantee |
| Mean relocations at k=9 | 3.0 | Three-correctable-event per-block threshold; nine injected events do not mean nine relocations |
| Silent corruption | 0 observed in the 2,700-trial M3 campaign | Limited to tested model, task and schedules |
| Current-source M3 model p95 | 10.134 ms at k=1; 172.769 ms at k=9 | Simulated engine time, not measured board latency |
| M2 complete-health-cycle campaign | 1,800 trials; verified recovery in recoverable scenarios; active-plus-backup corruption explicitly unrecoverable | Current-source host C-engine simulation |
| Static target stack analysis | 3,788 B worst reviewed chain; 4,404 B margin in 8 KiB reservation | Static ELF/.su analysis; runtime watermark still requires hardware measurement |
| Circuit simulation | 17/17 cases passed | Behavioural models with stated parasitic assumptions |
| Full local validation | 18/18 steps passed; zero skipped | Clang host tests, virtual HIL, KiCad ERC/DRC, connector map and SPICE |

The comparison is deliberately not framed as a speed win: dual-bank was faster at k=1 in the same model, while its verified task-0 recovery fell to 0% from k>=2. At k>=10, the earlier campaign reports explicit fail-closed rather than continued service; those historical results are not mixed into the current k=1..9 campaign. See [the current M3 benchmark](docs/final-benchmark-summary.md), [the M3 audit history](docs/audit/m3-sequential-fault-campaign-2026-12-29.md) and [the M2 benchmark audit](docs/audit/m2-current-source-benchmark-2026-12-29.md).

### Grok 47-finding audit

The latest closure register records **28 closed, 15 partial and 4 open** findings. It is not a 100% closure. The open Rev B2-J hardware items are the WDI debug-isolation jumper, bulk-capacitor/SPI-probe/MISO-bias additions, J7 protection, and routing/placement simplification. See [the full finding-by-finding closure register](docs/audit/grok-fixes-closure.md) and [the engineering stage ledger](docs/engineering-stage-ledger.md).

## Feasibility and limitations

A conditional input-power design envelope of **1.65 W** is available only for the documented NUCLEO USB 300 mA profile after successful enumeration, with SB1 OFF and external J7 loads disconnected. This is a manufacturer interface allocation, not a measured hard current limit. It represents 82.5% of a 2 W target, leaving a conditional 0.35 W margin. The complete-node physical power result remains **INCOMPLETE** pending calibrated bench measurements; the conditional envelope is not a physical pass claim.

No carrier has been assembled or electrically validated. Connector mating, solder quality, rail current/transients, real SPI waveforms, watchdog/reset timing, brownout recovery and runtime stack watermark remain physical test gates. J7 is an unprotected lab header, not a field-cable interface. Do not apply 5 V to the carrier.

## Build and validation

From the repository root:

```powershell
python scripts/run_all_tests.py --cc clang --json-out results/data/local-verification.json
python scripts/run_all_tests.py --cc clang --with-kicad --with-spice --json-out results/data/full-verification.json
```

Open the current design with `hardware/kicad/aegismem-nucleo-carrier-rev-b2j/aegismem-nucleo-carrier.kicad_pro`. Re-run CAD checks and exports after any schematic, footprint, net, track, zone, silkscreen or board-outline change.

## Project structure

| Directory | Purpose |
|---|---|
| `c_core/` | Portable C99 integrity and recovery engine |
| `firmware/` | STM32 startup, board adapter and NOR/FRAM drivers |
| `hardware/kicad/` | Versioned KiCad sources and manufacturing exports |
| `simulation/spice/` | B2-J circuit testbenches and runner |
| `experiments/`, `tests/` | Reproducible campaigns and regression tests |
| `tools/hil/`, `tools/lab/` | Virtual SPI harness and local engineering workstation |
| `docs/` | Architecture, methodology, audits and physical test plans |
| `web/` | Project evidence console; not a physical hardware simulator |

## Further reading

- [Engineering feasibility and innovation review](docs/feasibility-innovation-research-review.md)
- [Design overview](docs/design-overview.md)
- [Engineering methodology](docs/engineering-methodology.md)
- [Target timing budget](docs/target-timing-budget.md)
- [Physical validation plan - B2-J](docs/hardware/physical-validation-plan-rev-b2j.md)
- [Latest engineering handover](docs/audit/final-engineering-handover.md)
- [GitHub challenge branch](https://github.com/harie01/Self-Healing-Embedded-System/tree/challenge)
