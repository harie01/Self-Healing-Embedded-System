# AegisMem Design Overview

**Project:** AegisMem
**Current carrier revision:** Rev B2-J
**Track:** Electronics and Communication Engineering (ECE)

## 1. Problem

Embedded systems often depend on non-volatile memory to retain configuration, event records, task state and application data. A corrupted or permanently failing storage region can cause repeated read failures, stale state, or a reboot loop if firmware repeatedly accesses the same logical address.

A watchdog can restart a controller, but it cannot repair a damaged data region or change the mapping that points to it. A robust system needs to validate its recovery source, isolate the suspect region, relocate recoverable data and reconstruct the transaction state after an interrupted operation.

AegisMem addresses this specific problem for a bounded external SPI storage region. It is not a universal memory repair mechanism and does not repair arbitrary internal MCU flash.

## 2. Proposed solution

AegisMem combines a portable C99 recovery engine with an STM32L432KC controller, external SPI NOR for managed data, SPI FeRAM for persistent recovery metadata, and an external reset/watchdog supervisor.

The recovery sequence is:

1. Detect integrity evidence using SECDED ECC and block-level CRC32C.
2. On an uncorrectable ECC/CRC observation, apply Temporal–Replica Corroboration (TRC): perform two additional full reads and compare raw codewords plus stored CRC. If samples disagree, log READ_INSTABILITY and defer destructive action for that health cycle.
3. Classify stable media evidence separately from transient read-path and transport errors; do not treat every corrected bit as proof of a permanently bad cell.
4. Verify the backup independently before destructive action.
5. Persist recovery intent in the FeRAM journal.
6. Reserve and prepare a spare NOR region.
7. Copy data from the verified source and read back the complete destination.
8. Commit the new logical mapping only after verification.
9. Resume or resolve an interrupted transaction during cold boot.
10. Continue in a defined degraded mode or fail closed if no trustworthy recovery path remains.

## 3. Current hardware architecture

| Component | Current B2-J selection | Role |
|---|---|---|
| MCU | STM32L432KC on NUCLEO-L432KC | Runs the recovery engine and controls SPI devices |
| External NOR | Winbond W25Q16RVCNJM, 16 Mbit | Managed payload and spare regions |
| Journal FRAM | RAMXEED MB85RS64T, 64 Kbit | Persistent recovery metadata |
| Supervisor | TI TPS3828-33DBVR | Active-low reset and watchdog supervision |
| Carrier | KiCad Rev B2-J | Connects external storage and supervisor to the NUCLEO |

The carrier uses a shared SPI bus with separate NOR and FRAM chip-selects. The latest firmware profile uses a 2 MHz SPI clock and low GPIO speed on PB3/PB4/PB5 for NUCLEO-L432KC (legacy Rev A uses PA5/PA6/PA7). The carrier itself does not contain a separate MCU or a second independent storage die.

The three logical journal replicas share one FRAM package, power rail, SPI bus and controller. They are record-level redundancy, not independent physical failure domains. The active data, backup data and Golden Core also share one NOR die.

## 4. What is innovative

The project does not claim to invent ECC, CRC, bad-block management, wear levelling, journaling, watchdogs or memory self-test. Those are established techniques.

The defensible innovation is their integration into a small, explainable embedded recovery workflow:

- **Evidence-based fault classification:** correctable ECC evidence, CRC mismatch, verified readback result and verified backup state are treated as different evidence, not collapsed into one generic memory error.
- **Temporal–Replica Corroboration (TRC):** an uncorrectable ECC/CRC sample is re-read twice and compared byte-for-byte before a region can be treated as persistently damaged. Disagreeing samples are logged and deferred without consuming a spare. This is implemented and host-tested; it is not yet validated against physical SPI noise.
- **Recovery before remapping:** the system verifies that a usable source exists before it erases or overwrites a destination.
- **Transactional relocation:** recovery intent is persisted before destructive NOR operations; the replacement is read back and verified before the logical mapping changes.
- **Cold-boot reconstruction:** after power loss, the firmware resolves the persisted transaction rather than assuming the last RAM state was committed.
- **Health-gated watchdog policy:** WDI service is tied to accepted system/task health and recovery progress, not to an unconditional periodic heartbeat.
- **Explicit degraded/fail-closed behaviour:** non-critical service can be shed when safe recovery capacity is exhausted; the system must stop exposing untrusted state when no safe source remains.

The novelty is the bounded orchestration and verification of these mechanisms under a low-cost MCU, small FeRAM journal, NOR erase geometry, limited RAM and watchdog timing constraints. It is a system-level engineering contribution, not a new memory-cell technology.

### Comparison with established storage stacks

This project must be positioned honestly against existing work. littlefs already provides power-loss-safe copy-on-write filesystem operations, dynamic wear levelling and bad-block handling. Zephyr NVS already provides flash-backed key/value storage using a FIFO-managed circular buffer, sector recycling and CRC-protected metadata. AegisMem is not a replacement for either and does not claim to be a better general-purpose filesystem.

Its intended scope is narrower: a fixed logical-record service that tracks fault evidence, validates an independent recovery source, journals a relocation transaction, verifies the replacement before remapping, reconstructs interrupted state at cold boot, and gates an external watchdog on system health. The distinguishing contribution is this integration and policy in a small MCU/NOR/FeRAM design, not the invention of the underlying storage primitives.

## 5. Feasibility

### What is feasible now

- The core is portable C99 and can be compiled and tested on a host.
- The STM32L432KC firmware target has a cross-build path.
- The selected NOR and FeRAM support SPI operation at rates above the current 2 MHz firmware clock. The exact W25Q16RVCNJM order code is valid, but a distributor listing reports it as not normally stocked with a 32-week manufacturer lead time; procurement/sample availability is a schedule risk and must be checked before fabrication.
- The journal metadata is small relative to the 8 KiB FRAM capacity.
- The NOR page-program and sector-erase geometry is represented in the storage adapter and virtual-device tests.
- Deterministic software fault injection exercises corruption, stuck-at faults, interrupted transactions and cold-boot recovery.
- The B2-J carrier has KiCad ERC/DRC and netlist/connector checks.
- A new ngspice testbench covers the supply/load envelope, supervisor reset timing, WDI bias, watchdog timing, SPI edge/load behaviour and an intentional MISO-contention fault case.

### What is not yet proven

- The carrier has not been physically assembled and powered.
- The NUCLEO 3.3 V source impedance and complete-node current are assumptions in the SPICE model, not measurements.
- NOR/FRAM are represented by datasheet-bounded load/capacitance envelopes, not transistor-level silicon models.
- Actual SPI ringing, reset waveforms, watchdog timing, brownout behaviour and connector mating require a physical board and instruments.
- Worst-case complete health-cycle time must be measured against the TPS3828 minimum 0.9 s watchdog timeout.
- Power-loss data integrity on real NOR/FRAM requires controlled physical power-cut testing.
- Common-mode failure of the MCU, power rail, shared SPI bus, NOR die or FRAM die is not eliminated by the current architecture.

## 6. Validation methodology

Evidence is built in layers; each layer has a defined claim boundary.

| Layer | Method | What it can establish |
|---|---|---|
| Algorithm | C99 unit/integration tests, sanitizers and deterministic fault injection | Engine invariants and software recovery behaviour |
| Persistence model | Physical NOR geometry and power-cut model tests | Correctness against the implemented device model |
| Firmware integration | Host builds of actual NOR/FRAM drivers and physical adapter | Driver behaviour against controlled software devices |
| Virtual HIL | Stateful virtual SPI devices and injected transport faults | Firmware protocol handling, not electrical behaviour |
| Circuit SPICE | Datasheet-bounded transient models and parameter sweeps | First-order rail, reset, WDI and SPI electrical margins under stated assumptions |
| PCB CAD | KiCad ERC, DRC, netlist parity, pin-map and STEP checks | Design/export consistency, not assembled-board function |
| Physical HIL | Oscilloscope, logic analyser, current probe and controlled power-cut rig | Actual electrical operation and recovery behaviour on the prototype |

The simulation and validation artifacts are reproducible from the repository. Raw results, commands, software versions and limitations must be retained with every reported result.

## 7. Competition positioning

AEGISMEM belongs in the ECE track because the contribution spans digital logic, non-volatile storage interfaces, embedded firmware, reset/watchdog supervision, PCB design and power-failure behaviour.

Present it as a **self-healing external storage subsystem for embedded controllers**, not as a generic software application or an AI product.

The strongest demonstration is a controlled fault sequence: corrupt a logical block, show the ECC/CRC evidence, verify the backup, persist the recovery intent, relocate to a spare, confirm readback, and reboot at selected transaction boundaries to show that the journal restores a consistent mapping.

Do not claim 100% real-world reliability, radiation tolerance, automotive qualification, zero power-fail data loss on physical hardware, or measured power compliance until those claims have corresponding physical evidence.

## 8. Key references

- Winbond W25Q16RVCNJM exact-order-code listing and lead-time caveat: https://www.digikey.com/en/products/detail/winbond-electronics/W25Q16RVCNJM/29746432
- RAMXEED MB85RS64TPNF-G-AME2 product listing: https://www.ramxeed.com/products/feram/feram-products.html
- Winbond W25Q16RV transition notice: https://www.anglia.com/registration/pcn_ptn/docs/ptn/PTNW25Q16J280126.pdf
- littlefs design document (copy-on-write, power-loss and wear-leveling architecture): https://github.com/littlefs-project/littlefs/blob/master/DESIGN.md
- Zephyr NVS documentation (flash-backed key/value storage, sector recycling and CRC metadata): https://docs.zephyrproject.org/latest/services/storage/nvs/nvs.html
- TI TPS382x datasheet Rev O: https://www.ti.com/lit/ds/symlink/tps3828.pdf
- Winbond W25Q16RV datasheet Rev J: https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8919/W25Q16RV.pdf
- RAMXEED MB85RS64T datasheet: https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v1-E.pdf
- ST STM32L432KC datasheet DS11451 Rev 4: https://www.st.com/resource/en/datasheet/stm32l432kc.pdf
