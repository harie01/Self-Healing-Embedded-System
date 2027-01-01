# B2-M three-domain journal architecture and hardware feasibility

## Engineering decision

B2-M is now implemented as a **carrier plus a separate FRAM redundancy mezzanine**, with a corresponding firmware target. It is no longer only a simulator proposal. The native KiCad sources, routed copper, connector mapping, 2-of-3 physical journal/wear mapping, and target driver path exist in the working tree.

This is an engineering candidate, not a production or fabrication sign-off. KiCad ERC/DRC and host/ARM builds do not prove assembled-board signal integrity, solder quality, power integrity, or fault behaviour on real hardware.

## Physical topology

| Replica | Physical device | Bus | MCU pins | Carrier / mezzanine connection |
|---|---|---|---|---|
| R0 | MB85RS64TPNF-G-AME2 | SPI3 | PB3 SCK, PB4 MISO, PB5 MOSI, PB0 CS | Existing carrier FRAM U3 |
| R1 | MB85RS64TPNF-G-AME2 | SPI1 | PA5 SCK, PA6 MISO, PA7 MOSI, PA8 CS | Mezzanine U1; carrier J8/J7 |
| R2 | MB85RC64TA | I2C1 | PB6 SCL, PB7 SDA, address 0x50 | Mezzanine U2; carrier J7 |

The carrier NOR remains on SPI1 (PA5/PA6/PA7) with its own chip select on PA4. R1 shares the SPI1 wires with NOR but has a separate chip select. R0 uses SPI3 and R2 uses I2C1. Both SPI buses start at 2 MHz. I2C1 starts at 100 kHz; the selected FRAM supports higher rates, but the target timing and board rise time must be measured before increasing it.

### NUCLEO solder bridges

- SB15 must be OPEN to isolate PB3 from the LD3 user-LED load while PB3 is used as SPI3 SCK. SWO is unavailable while SPI3 uses PB3; SWD on PA13/PA14 remains available.
- SB16 and SB18 must be OPEN to isolate PB6/PB7 I2C1 from the PA6/PA5 A4/A5 nets now used by SPI1.
- The carrier silkscreen carries the three-bridge instruction. Verify the bridge state during assembly inspection.

The pin mux is supported by ST's STM32L432KC alternate-function table. The NUCLEO-L432KC connector table and solder-bridge section in UM1956 document the board-level connections.

## Connector and mechanical interface

The carrier exposes two headers:

**J7 ? I2C1 / R1 chip select**

| Pin | Net |
|---:|---|
| 1 | +3V3 |
| 2 | GND |
| 3 | I2C1_SCL |
| 4 | I2C1_SDA |
| 5 | FRAM1_CS_MCU |

**J8 ? SPI1**

| Pin | Net |
|---:|---|
| 1 | SPI1_SCK |
| 2 | GND |
| 3 | SPI1_MISO |
| 4 | SPI1_MOSI |

The mezzanine uses bottom-side female sockets J2 (1x5) and J1 (1x4), matching J7 and J8 respectively. Its board-coordinate translation onto the carrier is exactly X=+50.0 mm, Y=+2.0 mm. Under that translation:

- J2 pads 1?5 coincide with J7 pads 1?5, including net names.
- J1 pads 1?4 coincide with J8 pads 1?4, including net names.
- Mezzanine holes H1/H2 coincide with carrier holes H5/H6.

The mezzanine is 44 x 46 mm. Use M2.5 hardware and nominal 8 mm spacers for the intended raised sidecar mounting. The spacer height and underside clearance still require a 1:1 print and physical fit check; the CAD alignment check is not a physical assembly test.

## Mezzanine circuit

- U1: MB85RS64TPNF-G-AME2, 64-Kbit SPI FeRAM.
- U2: MB85RC64TA, 64-Kbit I2C FeRAM.
- R1/R2: 4.7 kOhm I2C pull-ups to +3V3.
- R3: 10 kOhm R1 chip-select pull-up.
- R4/R5: 10 kOhm SPI FRAM WP# and HOLD# pull-ups.
- C1/C2: 100 nF local decoupling, one at each FRAM.
- MB85RC64TA A0/A1/A2 are strapped low (7-bit address 0x50); WP is tied low for writable operation.
- A continuous B.Cu GND plane provides a local return path.
- The I2C driver performs a reversible eight-byte read/write/restore test in the reserved 0x1F00..0x1F07 scratch area. This validates the bus memory path; it is **not** a silicon identity register or proof that the fitted part is an MB85RC64TA.

## Journal and wear quorum

B2-M retains six journal slots, with two alternating slots on each physical FRAM:

- slots 0?1 -> R0 / SPI3
- slots 2?3 -> R1 / SPI1
- slots 4?5 -> R2 / I2C1

Each device also stores two copy-on-write wear metadata records at 0x0500 and 0x0550. The wear generation is accepted only when at least two physical devices agree on a valid generation and CRC. Wear updates are written and read back on all devices; two successful physical devices are required to commit.

Factory provisioning is intentionally stricter than normal operation: the initial durable journal and wear quorum must be created with all three FRAM domains present. After provisioning, operational startup and journal commits admit a two-of-three majority. One failed domain is tolerated; two failed domains are fail-closed.

### Cross-device commit protocol

1. Read both alternating slots on each reachable FRAM device and validate the record format, generation and CRC.
2. Select a journal map only when at least two physical devices contain the same valid generation and map. A higher sequence number on one device is not sufficient authority.
3. If one device is a valid but divergent minority, preserve the two-device quorum and repair that device's inactive slot from the majority map before publishing a new generation.
4. Write the next generation to the inactive slot on each available device. Each device counts only after a complete write and read-back decode/CRC verification.
5. A commit is acknowledged only after two distinct physical devices verify the same new generation. If fewer than two devices verify, return a journal error and do not authorize NOR erase or relocation.

### Split-brain policy

- **Two matching devices, one divergent device:** the two-vote map wins; the higher minority sequence is not promoted. The divergent device is healed before the next new commit.
- **Three different valid generations, equal-generation content conflict, or no two-device majority:** return `JOURNAL_CORRUPT` and fail closed. Do not pick the numerically newest record as a tie-breaker.
- **Two unavailable devices:** one surviving device is insufficient to select an authoritative map or commit. Fail closed; do not use the surviving replica as sole authority.

The policy is exercised by core journal tests and B2-M physical-HAL tests. The test matrix checks minority divergence, majority selection, healing on the next commit, and no-majority fail-closed behaviour.

## Failure-domain behaviour

| Failure | Journal quorum | NOR payload path | Expected policy |
|---|---|---|---|
| R0 FRAM die / SPI3 domain | R1 + R2 | Available on SPI1 | Continue degraded with quorum |
| R1 FRAM die only | R0 + R2 | Available on SPI1 | Continue degraded with quorum |
| R2 FRAM die / I2C1 domain | R0 + R1 | Available on SPI1 | Continue degraded with quorum |
| SPI1 bus | R0 + R2 | NOR unavailable; R1 unavailable | Keep evidence; defer destructive recovery |
| NOR die | R0 + R1 + R2 | Payload unavailable | Do not invent a restore source; reject/defer |
| Any two FRAM devices | No majority | Depends on SPI1 | Refuse journal commit / NOR erase |
| Common 3.3 V rail | No live bus | No live bus | Common-cause cut set; not tolerated |
| MCU failure | Data may remain in FRAM | No recovery executor | Outside B2-M fault-tolerance claim |

This is not full system independence. The MCU and 3.3 V supply remain common-cause domains. SPI1 is also shared by NOR and R1, so loss of SPI1 removes the payload device as well as one journal replica. ECRG must therefore defer relocation when the journal quorum exists but the payload cannot be read.

## Evidence-Convergent Recovery Gate

ECRG authorizes actions only after evidence converges:

- temporally stable fault evidence;
- SECDED uncorrectable status and task CRC mismatch where applicable;
- persistent-suspect and persisted-quarantine state;
- verified active payload or verified backup;
- transport health;
- journal quorum.

The decisions are DEFER, REJECT, AUTHORIZE_RELOCATION, and AUTHORIZE_BACKUP_REPAIR. Correctable ECC observations receive follow-up raw reads; a single corrected sample is not sufficient to trigger destructive recovery. Backup repair is authorized only from independently verified active data. The bounded fault ledger stores the decision and predicate mask in RAM for in-session audit; it is not power-loss-persistent history.

ECRG is a software authorization gate. Re-reading the same physical die is not independent physical evidence, and the gate does not make common-cause faults disappear.

## Feasibility and acceptance status

Implemented in source:
- separate SPI1, SPI3 and I2C1 driver contexts;
- MB85RC64TA driver with bounded transfers and reversible scratch self-test;
- six journal slots distributed over three FRAM devices;
- 2-of-3 journal and wear metadata quorum;
- degraded operational startup with two healthy domains;
- all-three requirement for initial factory provisioning;
- B2-M target build profile and regression tests;
- carrier and mezzanine KiCad PCB sources, connector labels, mounting alignment, B.Cu ground plane, and manufacturing exports.

Validated in the current local working tree:
- B2-M firmware driver suite: 24/24 tests passed, including physical-HAL split-brain quorum convergence and no-majority fail-closed;
- B2-M ARM target build completed;
- carrier schematic ERC: 0 violations;
- carrier PCB DRC: 0 violations, 0 unconnected items;
- mezzanine PCB DRC: 0 violations, 0 unconnected items;
- autorouter reported 0 unrouted nets on both boards;
- scripted connector-pad and mounting-hole alignment check passed.

Still required before fabrication/acceptance:
- hosted GitHub Actions run #262 passed validation and target-build jobs on the current challenge revision; rerun CI after any subsequent firmware, CAD or release-source change;
- 1:1 connector/mechanical fit check and physical assembly;
- oscilloscope measurements at SPI1, SPI3 and I2C1 pins;
- I2C rise-time and pull-up validation with actual board/cable capacitance;
- supply transient, reset, watchdog and brownout measurements;
- per-device removal, stuck-bus, NACK, write-protect and power-cut fault injection;
- FRAM endurance/retention and NOR erase power-cut tests on hardware;
- review of the mezzanine socket 3D model warning before relying on the full STEP assembly.

## Authoritative references

- ST, STM32L432KC datasheet DS11451 Rev 4: https://www.st.com/resource/en/datasheet/stm32l432kc.pdf
- ST, NUCLEO-32 boards UM1956, connector mapping and solder bridges: https://www.st.com/resource/en/user_manual/um1956-stm32-nucleo32-boards-mb1180-stmicroelectronics.pdf
- RAMXEED MB85RS64T SPI FeRAM: https://www.ramxeed.com/products/feram/s3.html
- RAMXEED MB85RC64TA I2C FeRAM: https://www.ramxeed.com/products/feram/i1.html
