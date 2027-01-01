# AegisMem

**Embedded memory integrity, fault containment and recovery.**

AegisMem is an ECE-oriented embedded prototype. Its portable C99 engine checks persistent data integrity, validates a trusted recovery copy, journals recovery intent, quarantines unsafe blocks, relocates recoverable data and fails closed when safe recovery is unavailable.

The current three-domain engineering candidate is **B2-M**: a NUCLEO-L432KC carrier plus a separate FRAM redundancy mezzanine. B2-J remains the earlier single-FRAM baseline. B2-M adds independent SPI3, SPI1 and I2C1 FRAM domains while retaining the single MCU and common 3.3 V rail as declared common-cause limits.

## Latest PCB design — B2-M

The current hardware is a two-board stack: the NUCLEO carrier holds the controller, NOR, R0 FRAM and supervisor; the separate mezzanine adds R1 and R2. The following are **copper-only KiCad plots** from the B2-M release directories. Silkscreen and fabrication annotations are deliberately excluded from these routing views so they cannot obscure traces or clip at board edges.

### NUCLEO carrier · 70 × 48 mm · 2 copper layers

| Top copper · F.Cu | Bottom copper · B.Cu |
|---|---|
| ![B2-M carrier top copper layer](hardware/kicad/aegismem-nucleo-carrier-rev-b2m/release/renders/aegismem-nucleo-carrier-F_Cu.svg) | ![B2-M carrier bottom copper layer](hardware/kicad/aegismem-nucleo-carrier-rev-b2m/release/renders/aegismem-nucleo-carrier-B_Cu.svg) |

Silkscreen, shown separately: [front](hardware/kicad/aegismem-nucleo-carrier-rev-b2m/release/renders/aegismem-nucleo-carrier-F_Silkscreen.svg) · [back](hardware/kicad/aegismem-nucleo-carrier-rev-b2m/release/renders/aegismem-nucleo-carrier-B_Silkscreen.svg)

[Open carrier KiCad project and release files](hardware/kicad/aegismem-nucleo-carrier-rev-b2m/)

### Three-FRAM redundancy mezzanine · 44 × 46 mm · 2 copper layers

| Top copper · F.Cu | Bottom copper · B.Cu |
|---|---|
| ![B2-M mezzanine top copper layer](hardware/kicad/aegismem-b2m-redundancy-mezzanine/release/renders/aegismem-b2m-redundancy-mezzanine-F_Cu.svg) | ![B2-M mezzanine bottom copper layer](hardware/kicad/aegismem-b2m-redundancy-mezzanine/release/renders/aegismem-b2m-redundancy-mezzanine-B_Cu.svg) |

Silkscreen, shown separately: [front](hardware/kicad/aegismem-b2m-redundancy-mezzanine/release/renders/aegismem-b2m-redundancy-mezzanine-F_Silkscreen.svg) · [back](hardware/kicad/aegismem-b2m-redundancy-mezzanine/release/renders/aegismem-b2m-redundancy-mezzanine-B_Silkscreen.svg)

[Open mezzanine KiCad project and release files](hardware/kicad/aegismem-b2m-redundancy-mezzanine/)

The mezzanine mounts above the carrier through J7/J8 and four M2.5 support points: two aligned carrier/mezzanine anchors and two far-edge outrigger holes. The two printed rails bridge the nominal 8.0 mm board-plane gap. CAD connector-pad alignment, mounting-hole geometry, copper keepouts and rail solid topology are checked; physical mating, insert retention, board strain and load behaviour remain unqualified.

### B2-M outrigger support concept

![B2-M assembled stack with outrigger rails](hardware/kicad/mechanical/b2m-outrigger-rails/release/b2m-outrigger-stack-iso.png)

![B2-M outrigger support plan view](hardware/kicad/mechanical/b2m-outrigger-rails/release/b2m-outrigger-stack-top.png)

[Mechanical support design, fastener stack-up and validation boundary](hardware/kicad/mechanical/b2m-outrigger-rails/README.md) · [Lower rail STL](hardware/kicad/mechanical/b2m-outrigger-rails/release/b2m-outrigger-rail-lower.stl) · [Upper rail STL](hardware/kicad/mechanical/b2m-outrigger-rails/release/b2m-outrigger-rail-upper.stl)

## System block diagram

![AegisMem B2-M three-physical-domain system architecture](docs/figures/aegismem-hardware-block-diagram.svg)

## Schematic and CAD

**B2-M carrier schematic:** [KiCad source](hardware/kicad/aegismem-nucleo-carrier-rev-b2m/aegismem-nucleo-carrier.kicad_sch) | [Netlist](hardware/kicad/aegismem-nucleo-carrier-rev-b2m/main-netlist.xml)

- [B2-M carrier KiCad project](hardware/kicad/aegismem-nucleo-carrier-rev-b2m/aegismem-nucleo-carrier.kicad_pro)
- [B2-M carrier PCB](hardware/kicad/aegismem-nucleo-carrier-rev-b2m/aegismem-nucleo-carrier.kicad_pcb)
- [B2-M carrier release package](hardware/kicad/aegismem-nucleo-carrier-rev-b2m/release/)
- [B2-M mezzanine PCB](hardware/kicad/aegismem-b2m-redundancy-mezzanine/aegismem-b2m-redundancy-mezzanine.kicad_pcb)
- [Mezzanine connectivity map](hardware/kicad/aegismem-b2m-redundancy-mezzanine/CONNECTIVITY.md)
- [Mezzanine release package](hardware/kicad/aegismem-b2m-redundancy-mezzanine/release/)
- [B2-M mechanical outrigger rails and STL release](hardware/kicad/mechanical/b2m-outrigger-rails/README.md)
- [B2-M architecture and acceptance design](docs/research/three-domain-journal-hardware-feasibility.md)

The B2-J carrier source and release remain available as the earlier baseline under hardware/kicad/aegismem-nucleo-carrier-rev-b2j/. Historical B2-J assets retained for reproducibility: [top render](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/renders/aegismem-b2j-top.png), [bottom render](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/renders/aegismem-b2j-bottom.png), and [schematic render](hardware/kicad/aegismem-nucleo-carrier-rev-b2j/renders/schematic/aegismem-nucleo-carrier.svg).

## At a glance

| Item | B2-M engineering candidate |
|---|---|
| MCU | STM32L432KC on separate NUCLEO-L432KC |
| External NOR | Winbond W25Q16RVCNJM, 16 Mbit / 2 MiB, on SPI1 |
| R0 | MB85RS64TPNF-G-AME2, SPI3 on PB3/PB4/PB5 |
| R1 | MB85RS64TPNF-G-AME2, SPI1 on PA5/PA6/PA7 |
| R2 | MB85RC64TA, I2C1 on PB6/PB7, address 0x50 |
| Supervisor | TI TPS3828-33, reset and watchdog |
| Bus rates | SPI1/SPI3 2 MHz; I2C1 100 kHz initial |
| Carrier | 2 layers; 70 x 48 mm; 6 M2.5 NPTH support/mounting holes |
| Mezzanine | 2 layers; 44 x 46 mm; 4 M2.5 mounting holes (2 aligned + 2 outrigger) |
| CAD | KiCad 10.0.6 |
| Board status | CAD-verified engineering candidate; not fabricated or physically qualified |

## Recovery method

1. Detect integrity faults using ECC and CRC checks.
2. If an ECC/CRC observation fails, apply Temporal-Replica Corroboration (TRC): compare two further complete reads with the first raw codeword and CRC; defer destructive action if samples disagree.
3. Validate the recovery source before using it.
4. Persist recovery intent and state in FRAM.
5. Quarantine the affected logical block.
6. Relocate data to a spare NOR block and verify readback.
7. Continue in a defined degraded state where safe; otherwise fail closed.

B2-M maps the six journal slots as two alternating slots on each of three physical FRAM devices. Journal and wear metadata use a two-of-three physical-device quorum. One FRAM device failure is tolerated after initial factory provisioning; two failed devices fail closed. AegisMem manages an external storage region; it is not a self-repairing memory chip, AI repair system or universal MCU-flash repair mechanism.

## Innovation and trade-offs

The recovery innovation is the combination of Temporal-Replica Corroboration (TRC) and the Evidence-Convergent Recovery Gate (ECRG). TRC requires a failing raw read to be reproduced by two subsequent complete reads. ECRG then requires stable fault evidence, ECC/CRC evidence where applicable, a verified recovery source, healthy transport and a read-only 2-of-3 journal quorum before relocation or quarantine. Backup repair is a separate action and is authorized only from independently verified active data. Correctable ECC observations receive two raw confirmation reads before they count toward the persistent-suspect threshold.

B2-M takes the journal beyond logical replication: R0 is on SPI3, R1 shares SPI1 with the NOR on a separate chip select, and R2 is on I2C1. Wear metadata is also replicated to all three FRAM devices with a 2-of-3 generation/CRC quorum. Normal operation admits two healthy domains; initial factory provisioning requires all three. The I2C FRAM driver uses a reversible eight-byte scratch test to verify the read/write path, not to claim silicon identification. ECRG decisions and ten predicate bits are retained in a bounded RAM ledger for in-session audit; this ledger is not power-loss-persistent history.

The B2-M firmware driver suite passed 24/24 tests after adding split-brain quorum recovery and machine-readable UART event export. The latest integrated core/firmware/HIL/release/failure-domain suite passed 20/20 steps (64 C-core tests, 5 E-02 tests, 93 Python tests with one historical skip, and 51 virtual-SPI HIL checks). Both B2-M operational and factory-provisioning ARM ELFs built locally and passed the target ELF/stack checker. Hosted GitHub Actions run #266 passed both validation and target-build jobs on the previous outrigger revision, including the B2-M operational/factory and UART diagnostic images. Current-commit hosted validation is tracked in the repository Actions history. This is software/CI evidence, not physical-board qualification. The operational image's static worst-case call-chain estimate is 3,876 B against 8,192 B reserved (4,316 B margin); this is static analysis, not a measured runtime stack watermark. Carrier ERC reports 0 errors/0 warnings; carrier DRC reports 0 violations, 0 unconnected pads and 0 schematic-parity/footprint issues; mezzanine DRC reports 0 violations and 0 unconnected pads. The reproducible B2-M package contains 60 carrier and 51 mezzanine hashed release artifacts. These are local software/CAD results, not physical signal-integrity or power-fault validation.

The topology still has hard limits: SPI1 failure removes both R1 and the NOR payload path; the MCU and 3.3 V rail remain common-cause domains. If SPI1 is unavailable, journal quorum alone is not enough to authorize relocation because the application payload cannot be verified. ECRG must defer. In the tested model AegisMem contains deeper sequential faults than the dual-bank baseline, but costs more recovery time and write/erase work. It is a fault-containment design, not a latency-optimised memory driver.

The web console includes a built-in offline diagnostic layer: it decodes all nine firmware event codes, eight evidence flags and ten ECRG predicates; checks event/evidence consistency, TRC/ECRG gate logic, duplicate and missing sequences, uint32 wrap, repeated block activity and failed outcomes; and presents a sequence-ordered fault/recovery timeline with per-event inspection. It imports JSON/JSONL and exports local Markdown, versioned JSON and CSV. Optional Web Serial capture uses only the read-only EVENTS JSON command, is capped at 30 seconds/64 events/256 KB, and the firmware RX parser consumes at most 32 bytes per main-loop pass. Lab mutation/fault-injection commands remain behind a separate compile-time option that defaults OFF. No telemetry is uploaded and no model provider is called. The future AI contract now includes explicit provider-specific consent, request sanitization, privacy/capability checks, evidence-grounded response validation and bounded invocation; provider adapters and inference remain unimplemented. See [intelligence architecture and safety boundary](docs/ai-integration.md).

## Methodology and evidence

The engineering workflow separates software, target-build, CAD and circuit-model evidence:

- **Software:** strict C99 build, unit/regression tests, deterministic seeded fault injection and paired architecture comparisons.
- **Target:** GNU Arm cross-build for STM32L432KC, ELF/linker checks and static memory/stack-budget analysis.
- **CAD:** KiCad ERC/DRC, carrier schematic-to-PCB net checks, NUCLEO/J7/J8 connector mapping, mezzanine connector/hole alignment, F.Cu/B.Cu keepout and copper-clearance checks, STEP placement review, STL manifold/fastener-stack verification and release-file SHA-256 verification.
- **Circuit models:** 17 ngspice cases for the B2-J baseline covering rail/source corners, brownout/reset, WDI bias, watchdog timing, SPI edge loading and an intentional MISO-contention negative test. These are not extracted B2-M signal-integrity simulations.

### Selected benchmark results

| Evidence | Result | Interpretation |
|---|---:|---|
| M3 current-source sequential-fault campaign | 2,700 paired trials; 100 per fault depth k=1..9 across three architectures | Compiled host C-engine simulation; source/library/raw CSV hashes verified |
| M4 cross-task fault-topology campaign | 2,400 paired trials; 100 per fault depth k=1..8 across three architectures; all four task roles exercised | Deterministic paired random schedules; source/library/harness/raw CSV hashes verified; simulation only |
| AegisMem application API availability | 100% in tested k=1..9 workload | One task-0 sequential-fault schedule, not a hardware guarantee |
| Mean relocations at k=9 | 3.0 | Three-correctable-event per-block threshold; nine injected events do not mean nine relocations |
| Silent corruption | 0 observed in the 2,700-trial M3 campaign | Limited to tested model, task and schedules |
| Current-source M3 model p95 | 10.134 ms at k=1; 172.769 ms at k=9 | Simulated engine time, not measured board latency |
| M2 complete-health-cycle campaign | 1,800 trials; verified recovery in recoverable scenarios; active-plus-backup corruption explicitly unrecoverable | Current-source host C-engine simulation |
| Static target stack analysis | 3,876 B worst reviewed chain; 4,316 B margin in 8 KiB reservation | Rebuilt runtime and factory ARM ELFs with GNU Arm 15.2.1 after TRC; static ELF/.su analysis; runtime watermark still requires hardware measurement |
| Circuit simulation | 17/17 cases passed | Behavioural models with stated parasitic assumptions |
| B2-M firmware driver suite | 24/24 tests passed | Includes per-device failure, cross-device commit, split-brain convergence/no-majority fail-closed, UART JSONL export and I2C FRAM scratch test |
| B2-M ARM operational + factory images | Prior hosted ARM build and ELF/stack checks are historical evidence; this integration commit still requires a fresh hosted target-build | B2-M driver host tests pass (22/22); compiled C ECRG exhaustive test covers 2,048 predicate combinations; independent reference model reports 0 safety-invariant violations; see `docs/EC02_ROUND1_ALIGNMENT.md` |
| B2-M failure-domain matrix | 11 physical domains; 7 service dependencies; 2-of-3 single/double-fault matrix generated | Deterministic dependency model; no invented FIT rates |
| B2-M CAD | Carrier ERC 0/0; DRC 0; parity 0; mezzanine DRC 0 | CAD-only; physical fit, signal integrity and power validation remain open |
| B2-M release integrity | 60 carrier + 51 mezzanine files SHA-256 verified | Includes Gerber copper/mask/paste/silkscreen/fab, PTH/NPTH drill, placement, STEP and copper-only SVG routing layers; visible silkscreen text bounds are checked separately |

The comparison is deliberately not framed as a speed win: dual-bank was faster at k=1 in the same model, while its verified task-0 recovery fell to 0% from k>=2. At k>=10, the earlier campaign reports explicit fail-closed rather than continued service; those historical results are not mixed into the current k=1..9 campaign. See [the M4 cross-task methodology and results](docs/research/m4-cross-task-methodology.md), [the current M3 benchmark](docs/final-benchmark-summary.md), [the M3 audit history](docs/audit/m3-sequential-fault-campaign-2026-12-29.md) and [the M2 benchmark audit](docs/audit/m2-current-source-benchmark-2026-12-29.md).

### Grok 47-finding audit

The 47-finding Grok register is a **legacy B2-J/B2-K audit**, not a closure score for the current B2-M carrier-plus-mezzanine revision. Its latest recorded count is 29 closed, 15 partial and 3 open; physical-fit and electrical qualification items remain outside CAD-only closure. Do not transfer that count to B2-M. See [the full historical finding-by-finding register](docs/audit/grok-fixes-closure.md), [the B2-M architecture and feasibility record](docs/research/three-domain-journal-hardware-feasibility.md), and [the engineering stage ledger](docs/engineering-stage-ledger.md).

## Feasibility and limitations

The pin mux is feasible on STM32L432KC: PB3/PB4/PB5 provide SPI3, PA5/PA6/PA7 provide SPI1, and PB6/PB7 provide I2C1. B2-M requires NUCLEO bridges SB15, SB16 and SB18 open. SWO is unavailable while PB3 is used as SPI3 SCK; SWD remains available. SPI1 is shared by NOR and R1, with independent chip selects. The I2C1 bus starts at 100 kHz with 4.7 kOhm pull-ups.

The three FRAM devices still share the carrier's 3.3 V rail and the single STM32L432KC. No separate power domain or independent recovery controller is present. A SPI1 fault removes the NOR and R1 together, so the system must retain journal evidence but defer data relocation until a payload source is independently verified. The reversible I2C scratch test proves a read/write path only; MB85RC64TA has no JEDEC-style ID register.

The conditional 1.65 W NUCLEO USB input envelope described in the earlier power analysis is not a measured B2-M system power result. The mezzanine adds two FRAM devices and pull-ups; total-node current, rail transients, brownout behaviour and reset timing must be measured on the assembled B2-M stack.

No B2-M carrier or mezzanine has been assembled or electrically validated. Connector mating, spacer height, underside clearance, solder quality, I2C rise time, SPI waveforms, watchdog/reset timing, brownout recovery, runtime stack watermark and fault-injection behaviour on populated hardware remain acceptance gates. J7/J8 are internal board-to-board interfaces, not field-cable connectors. Do not apply 5 V.

## Build and validation

From the repository root, run the integrated software/engineering suite:

    python scripts/run_all_tests.py --cc clang --json-out results/data/local-verification.json

The B2-M host driver suite and ARM target use the firmware CMake profile with AEGIS_BOARD_NUCLEO_L432KC=ON and AEGIS_BOARD_B2M=ON. Re-run firmware tests, ARM ELF checks, KiCad ERC/DRC, connector mapping and release-manifest verification after any firmware, schematic, footprint, net, track, zone, silkscreen or board-outline change.

The authoritative B2-M carrier project is hardware/kicad/aegismem-nucleo-carrier-rev-b2m/aegismem-nucleo-carrier.kicad_pro. The mezzanine project is in hardware/kicad/aegismem-b2m-redundancy-mezzanine/.

## Project structure

| Directory | Purpose |
|---|---|
| `c_core/` | Portable C99 integrity and recovery engine |
| `firmware/` | STM32 startup, board adapter and NOR/FRAM drivers |
| `hardware/kicad/` | Versioned KiCad sources and manufacturing exports |
| simulation/spice/ | Circuit testbenches and runner; B2-M physical measurements remain open |
| `experiments/`, `tests/` | Reproducible campaigns and regression tests |
| `tools/hil/`, `tools/lab/` | Virtual SPI harness and local engineering workstation |
| `docs/` | Architecture, methodology, audits and physical test plans |
| `web/` | Project evidence console; not a physical hardware simulator |

## Further reading

- [Engineering feasibility and innovation review](docs/feasibility-innovation-research-review.md)
- [B2-M three-domain journal architecture and hardware feasibility](docs/research/three-domain-journal-hardware-feasibility.md)
- [AI diagnostic integration and safety boundary](docs/ai-integration.md)
- [B2-M assembly and bring-up](docs/hardware/b2m-assembly-and-bringup.md)
- [ECRG and journal failure-domain design](docs/research/ecrg-and-journal-failure-domains.md)
- [Current B2-M system design overview](docs/design-overview.md)
- [Engineering methodology](docs/engineering-methodology.md)
- [Target timing budget](docs/target-timing-budget.md)
- [Physical validation plan - B2-J](docs/hardware/physical-validation-plan-rev-b2j.md)
- [Latest engineering handover](docs/audit/final-engineering-handover.md)
- [GitHub challenge branch](https://github.com/harie01/Self-Healing-Embedded-System/tree/challenge)
