# AegisMem System Design Overview

**Current hardware candidate:** B2-M carrier + separate three-FRAM redundancy mezzanine  
**Controller:** STM32L432KC on NUCLEO-L432KC  
**Engineering status:** software and CAD candidate; physical qualification incomplete

## 1. Problem and scope

Embedded controllers depend on non-volatile storage for application records, configuration and recovery metadata. A damaged region can cause repeated read failures, stale state or reboot loops if firmware continues to trust the same logical mapping.

A watchdog can restart a controller, but it cannot reconstruct a trustworthy payload, repair a damaged NOR cell or make a failed storage path independent. AegisMem addresses this narrower problem with a bounded external-storage recovery manager: detect and corroborate integrity faults, validate a recovery source, persist transaction intent, relocate recoverable data, verify the destination and reconstruct interrupted transactions after reset.

AegisMem is **not** a self-repairing memory IC, an SRAM BISR circuit, a universal internal-MCU-flash repair mechanism, a general-purpose filesystem or a certified automotive safety subsystem.

## 2. Current B2-M system architecture

The authoritative hardware candidate is B2-M. It supersedes B2-J as the current three-physical-domain engineering direction; B2-J remains a historical baseline.

| Element | B2-M implementation | Responsibility |
|---|---|---|
| MCU | STM32L432KC on NUCLEO-L432KC | Executes recovery state machine and controls storage |
| Payload | Winbond W25Q16RVCNJM, 16 Mbit / 2 MiB, SPI1 | Managed application region and spare NOR blocks |
| R0 | MB85RS64TPNF-G-AME2, SPI3 | First physical journal/wear-metadata replica |
| R1 | MB85RS64TPNF-G-AME2, SPI1 | Second physical journal/wear-metadata replica on mezzanine |
| R2 | MB85RC64TA, I2C1 address 0x50 | Third physical journal/wear-metadata replica on mezzanine |
| Supervisor | TI TPS3828-33 | External reset/watchdog supervision |
| Carrier | 2-layer, 70 × 48 mm | NUCLEO interface, NOR, R0, supervisor and mezzanine headers |
| Mezzanine | 2-layer, 44 × 46 mm | R1 and R2 FRAM devices, pull-ups, local decoupling and test points |

### 2.1 Physical bus mapping

- **SPI3 / R0:** PB3 SCK, PB4 MISO, PB5 MOSI, PB0 chip select. SB15 must be open to isolate the NUCLEO user-LED load; SWO is unavailable while PB3 is used for SPI3 SCK. SWD remains available.
- **SPI1 / NOR + R1:** PA5 SCK, PA6 MISO, PA7 MOSI. NOR uses PA4 chip select; R1 uses PA8 chip select. Access is serialized because both devices share the SPI1 wires.
- **I2C1 / R2:** PB6 SCL, PB7 SDA, 7-bit address 0x50, initially 100 kHz. SB16 and SB18 must be open to isolate the NUCLEO A4/A5 connections.
- **Mezzanine interface:** carrier J7 carries 3V3, GND, I2C1 SCL/SDA and R1 CS; J8 carries SPI1 SCK, GND, MISO and MOSI. Bottom-side mezzanine sockets mate with the carrier headers. CAD coordinate alignment is checked; connector engagement, spacer height and underside clearance are not physically qualified.

The three FRAMs have separate dies and communication paths, but they share the controller and 3.3 V rail. R1 also shares SPI1 with the NOR. Therefore, this is three-device journal redundancy, not full end-to-end system independence.

### 2.2 Journal quorum and commit protocol

Six alternating journal slots are distributed as two slots per physical FRAM: slots 0–1 on R0, 2–3 on R1 and 4–5 on R2. Wear metadata is also replicated across the three devices. A generation is authoritative only when at least two distinct devices contain matching valid generation/map or wear metadata with valid CRC.

A commit follows this sequence:

1. Read and validate both alternating slots on every reachable FRAM.
2. Select a journal map only when at least two physical devices agree on the same valid generation and map.
3. Treat a higher sequence on one divergent device as a minority, not as authority. Preserve the quorum and heal the divergent device's inactive slot from the majority map before the next new commit.
4. Write the next generation to inactive slots and require complete write/read-back decode and CRC verification on each device.
5. Acknowledge only after two distinct physical devices verify the same generation. If fewer than two verify, return a journal error and prohibit NOR erase or relocation.

Three different generations, equal-generation content conflict or no two-device majority result in JOURNAL_CORRUPT and fail-closed behaviour. Two unavailable FRAMs leave no quorum. Factory provisioning requires all three devices; normal operation can continue with any two healthy domains.

### 2.3 Failure-domain limits

| Fault | What remains | Required policy |
|---|---|---|
| One FRAM die/domain unavailable | Two FRAM devices and NOR may remain | Continue degraded with a verified 2-of-3 quorum |
| Two FRAM devices unavailable | No majority | Fail closed; no journal commit or destructive NOR operation |
| SPI1 unavailable | R0 and R2 journal paths may remain; NOR and R1 are unavailable | Preserve evidence; defer relocation because the payload path is unavailable |
| NOR die unavailable | Journal may remain available | Do not invent a restore source; reject/defer recovery |
| Common 3.3 V rail failure | No live storage bus | Common-cause cut set; not tolerated |
| MCU failure | Persistent data may remain, but no recovery executor is available | Outside the B2-M fault-tolerance claim |

The 2-of-3 journal does not make the MCU, power rail or payload device redundant. In particular, journal quorum is necessary but not sufficient to authorize relocation: the payload source must also be independently verified and reachable.

## 3. Recovery algorithm and defensible innovation

AegisMem combines established ECC, CRC, journaling, bad-region management and watchdog techniques. Its contribution is their bounded, evidence-driven orchestration under a small MCU, NOR erase geometry, limited RAM and power-interruption constraints. It does not claim to invent these primitives.

1. Detect integrity evidence using SECDED ECC and block CRC32C.
2. Apply **Temporal-Replica Corroboration (TRC)** to integrity-failing reads: perform two additional complete reads and compare raw codewords and stored CRC. A changing sample is READ_INSTABILITY and defers destructive action; repeated reads are temporal evidence, not independent physical replicas.
3. Separate media-integrity evidence from transient transport faults. Timeout, bus error or unstable reads do not prove a damaged NOR cell.
4. Verify the active payload or backup independently before choosing a recovery source.
5. Evaluate the **Evidence-Convergent Recovery Gate (ECRG)**. It requires convergent fault evidence, valid source data, healthy transport and a read-only 2-of-3 journal quorum.
6. Persist recovery intent before destructive NOR operations.
7. Quarantine the affected logical region, allocate a spare, copy from the verified source and read back the destination.
8. Commit the new logical mapping only after the destination verifies.
9. Reconstruct or resolve interrupted transactions during cold boot.
10. Continue in a defined degraded state or fail closed when no trustworthy recovery path remains.

ECRG decisions are DEFER, REJECT, AUTHORIZE_RELOCATION and AUTHORIZE_BACKUP_REPAIR. An authorization decision is not itself a storage mutation; the later journal commit remains the durability barrier. Backup refresh may use only independently verified active data.

## 4. Diagnostics and future AI boundary

The current web console performs deterministic, local analysis of the bounded firmware event stream. It decodes event codes, evidence flags and ECRG predicates; checks sequence consistency and gate logic; and exports local Markdown, JSON and CSV reports. Optional Web Serial capture is read-only and bounded. No telemetry is uploaded, and the console cannot write FRAM/NOR, remap blocks, erase storage, reset the MCU or service the watchdog.

A future provider-neutral AI integration contract is documented separately. It defines explicit provider-specific consent, sanitized numeric evidence, privacy/capability checks, bounded invocation and evidence-linked response validation. **No AI provider, model runtime, inference endpoint or live AI call is implemented.** Any future AI output is advisory only. The deterministic C firmware remains the sole authority for quarantine, journal commit, relocation, backup repair and watchdog behaviour.

See [AI integration and safety boundary](ai-integration.md).

## 5. Validation model and evidence boundaries

| Evidence layer | Current method | What it establishes | What it does not establish |
|---|---|---|---|
| Core software | C99 unit/integration tests and deterministic fault injection | Tested state-machine and recovery invariants | Field reliability or physical storage behaviour |
| Firmware drivers | Host tests, physical-HAL test doubles and virtual-SPI HIL | Driver protocol handling and fault-path behaviour | Electrical signal integrity on a populated board |
| ARM target | GNU Arm cross-build and ELF/stack checks | Target image builds and static image constraints | Flash/execute success or measured runtime stack watermark |
| CAD | KiCad ERC/DRC, netlist parity, pin-map and connector-alignment checks | Schematic/PCB consistency and routed connectivity | Mechanical mating, solder quality, power integrity or EMC |
| Circuit models | ngspice behavioural cases | First-order behaviour under stated model assumptions | Transistor-level silicon behaviour or measured waveforms |
| Physical HIL | Not yet completed | Required future evidence | No physical qualification claim is currently permitted |

The current B2-M evidence reported by the repository includes a 24/24 firmware driver suite, local operational and factory ARM builds with ELF/stack checks, carrier ERC 0 errors/0 warnings, carrier DRC 0 violations/0 unconnected items, mezzanine DRC 0 violations/0 unconnected items, and zero unrouted nets reported by the autorouter. The integrated host/core/firmware/HIL/release/failure-domain suite is reported as 20/20 steps. Hosted GitHub Actions run #262 passed both validation and target-build jobs on the current challenge revision, including B2-M operational/factory and UART diagnostic images. These are software and CAD results, not physical qualification.

Before fabrication or acceptance, complete: rerun hosted CI after any further source changes; 1:1 fit/overlay and real NUCLEO mating checks; review of the mezzanine socket 3D-model self-interference warning; oscilloscope/logic-analyser checks on SPI1, SPI3 and I2C1; I2C rise-time and pull-up measurements; rail transient/current and brownout/reset/watchdog timing measurements; per-device removal, stuck-bus, NACK, write-protect and power-cut fault injection; NOR erase power-cut tests; FRAM retention/endurance checks; and runtime stack high-water measurement.

## 6. Project positioning

Position AegisMem as a **transactional fault-containment and recovery manager for a bounded external non-volatile storage region**. It is an ECE system project spanning digital integrity logic, embedded C, serial memory interfaces, reset/watchdog supervision, PCB design and power-failure behaviour.

Do not claim universal memory repair, zero data loss on physical hardware, automotive qualification, radiation tolerance, safety certification or measured power compliance without corresponding physical evidence.

## 7. Primary engineering references

- [B2-M three-domain journal architecture and hardware feasibility](research/three-domain-journal-hardware-feasibility.md)
- [ECRG and journal failure-domain design](research/ecrg-and-journal-failure-domains.md)
- [B2-M carrier design notes](../hardware/kicad/aegismem-nucleo-carrier-rev-b2m/README.md)
- [B2-M mezzanine design notes](../hardware/kicad/aegismem-b2m-redundancy-mezzanine/README.md)
- [AI integration and safety boundary](ai-integration.md)
- [Engineering methodology](engineering-methodology.md)
