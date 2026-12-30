# AegisMem Feasibility and Innovation Research Review

**Review date:** 2026-12-30
**Software implementation baseline:** `challenge` at `a050dbd8142376046704d92c513e0c05ee9f4c3364947f8433152ce5cfb7f072` before the temporal-corroboration change. The current working tree contains the additional implementation and test described in Section 5.4.
**Purpose:** Strengthen the Round 1 feasibility and innovation case using manufacturer documentation, established memory-reliability methods, current research, system-level failure analysis, manufacturing constraints and India deployment realities.

> **Evidence rule:** This is a design/research review, not a qualification report. It does not certify the PCB, prove physical recovery, establish a safety integrity level, or turn simulated outcomes into field reliability data. Features marked **proposed** are not claimed as implemented.

## 1. Executive assessment

AegisMem is best described as a **transactional fault-containment and recovery manager for an external non-volatile data region**, implemented as a portable C99 engine with an STM32L432KC adapter, SPI NOR data storage and SPI FeRAM recovery metadata.

It is not a self-repairing memory IC, an SRAM BISR circuit, a universal internal-flash repair mechanism, or a certified automotive safety subsystem.

The strongest defensible contribution is the integration of:

1. word-level SECDED and end-to-end block integrity checking;
2. recovery-source validation before any destructive action;
3. durable recovery intent and journal-based reboot reconstruction;
4. logical quarantine and remapping to a verified spare;
5. explicit service degradation based on task criticality;
6. fail-closed behaviour when no trustworthy recovery path remains; and
7. a backend-neutral C recovery engine with host, virtual-SPI and target integration paths.

These are established engineering building blocks. The innovation is the **bounded, explainable orchestration of these mechanisms under MCU memory, power, timing, storage geometry and service-continuity constraints**. Do not claim that AegisMem invented ECC, redundancy, bad-block management, wear levelling, journaling, BIST or BISR.

## 2. What existing technology already does

| Established method | What it already solves | Limitation / AegisMem opportunity |
|---|---|---|
| SECDED ECC | Corrects a single-bit error and detects a double-bit error within the protected codeword | Does not by itself restore a failed block, preserve an application-level backup, remap addresses or manage degraded service |
| CRC / end-to-end checks | Detects corruption across a larger data unit | Detects but does not correct; CRC is not authentication and has finite collision probability |
| BIST / BISR | Tests embedded memory arrays and can remap defective rows/columns to spare rows/columns | Usually designed into the memory macro/SoC and its manufacturing test flow; AegisMem instead manages an external SPI storage region at firmware level |
| NAND/FTL bad-block management | Maintains logical-to-physical mapping, ECC, wear levelling and bad-block retirement | Mature flash controllers already do much of this; AegisMem must not present simple block remapping as novel |
| EEPROM emulation / journaling | Uses multiple pages, copy/transfer protocols, metadata and recovery after reset | Established vendor middleware already handles asynchronous resets and power failures; AegisMem needs to show its different scope and policy |
| Watchdog / reset supervisor | Detects missing heartbeat or supply/reset conditions and restarts the controller | A reset does not repair persistent data or change a bad logical mapping |
| RAID-like replication / quorum | Tolerates some replica-level corruption or loss | Replicas on the same chip, bus, power rail and firmware are not independent against common-mode failure |

A 2026 paper on synchronous SRAM BIST–BISR already combines March tests, fault injection, spare-row remapping and post-repair testing. ST's AN4894 Rev 12 (July 2026) already describes EEPROM emulation with page swapping, wear levelling and robustness to asynchronous resets/power failure. Therefore the novelty claim must be narrower and more precise than “we invented self-healing memory”.

## 2.1 Research landscape and what AegisMem should learn from it

A review of relevant research and established practice shows several distinct families of self-healing systems. They solve different failure domains; none should be treated as a direct drop-in replacement for this project.

| Research / engineering family | Representative work | Main technique | What transfers to AegisMem | What does not transfer directly |
|---|---|---|---|---|
| Memory-array BIST/BISR | Flash NOR/NAND BISR research; synchronous-SRAM BIST–BISR framework | March tests, redundancy analysis, spare-row/column remapping, post-repair test | Test a free spare before allocating it; verify the repaired destination after remap | These methods are commonly implemented inside a memory macro or FPGA fabric. Firmware cannot repair the internal NOR cell array or address decoder. |
| ECC + scrubbing + logic redundancy | 2024 FPGA RISC-V hardening study | TMR/replication combined with configuration-memory ECC scrubbing | Combine correction with periodic scrubbing and test the combined effect, not ECC in isolation | TMR hardware voters and FPGA configuration scrubbing are not available on the selected STM32L432/NOR carrier. |
| Software/component recovery | SuperGlue (DSN 2016) | Interface-driven micro-reboot and recovery dependencies | Keep recovery boundaries explicit and make service restoration bounded | It targets component-based OS services, not persistent NOR relocation transactions. |
| Peripheral rollback | Phoenix (USENIX ATC 2015) | Lightweight checkpointing of software and peripheral state | Include peripheral transaction state in the recovery model; do not assume RAM state is enough | Its checkpointing model is not a NOR bad-region allocator or a FRAM quorum journal. |
| Autonomous system FDIR | NASA ACORN and NASA fault-protection practices | State-machine monitors, symptoms/alarms, guarded responses, isolation and safe-mode priorities | Formalize symptom-to-response mapping, fault containment, multiple response levels and false-alarm tolerance | Spacecraft fault management operates at broader subsystem/mission scale and has independent sensor/actuator failure analysis unavailable here. |
| Count/threshold diagnosis | Online diagnosis and recovery research | Distinguish transient, intermittent and permanent faults through persistence evidence | Avoid retiring a block after one ambiguous sample; maintain bounded event history and thresholds | A count alone is not a diagnosis and cannot distinguish a shared SPI fault from a media defect without corroborating observations. |
| NAND/FTL and embedded filesystems | littlefs, Zephyr NVS and commercial flash translation layers | Copy-on-write, metadata CRC, sector rotation, wear levelling and bad-block handling | Compare against mature storage primitives and state clearly why the scope differs | AegisMem should not claim to outperform a filesystem or full FTL without equal-capacity, equal-workload experiments. |

The research lesson is that self-healing is a closed-loop process: detect, diagnose, contain, recover, verify, and learn from the event. The early embedded self-repair literature identifies redundant capacity and reconfiguration as prerequisites. SuperGlue and Phoenix demonstrate software-level recovery boundaries. NASA FDIR guidance emphasizes guarded responses, containment, safe states and false-alarm tolerance. Memory BISR research emphasizes post-repair verification. These strands support a design that does not jump directly from one bad read to permanent retirement.

**Research boundary:** this is a targeted review of representative research families and standards/practice, not a claim to have exhaustively enumerated every self-healing embedded system or every paper worldwide. Novelty must be stated relative to this surveyed prior art and not as a universal first.

## 3. Manufacturer facts that constrain the present design

### 3.1 Current SPI NOR: Winbond W25Q16RVCNJM

Winbond's product page identifies the exact W25Q16RVCNJM as a 16-Mbit part, 2.7–3.6 V, -40°C to +105°C, SOP-8 150-mil, SPI/Dual/Quad capable. The product page lists **no built-in ECC**, **no automotive status/grade**, and **no committed longevity support** for this exact part.

The W25Q16RV datasheet describes 256-byte pages, 4-KiB sector erase, minimum 100,000 program/erase cycles and more than 20-year retention under the datasheet's stated conditions. Its AC table gives page program up to 2 ms and 4-KiB sector erase up to 240 ms maximum. These values must be tied to the exact datasheet revision and operating conditions, not copied from an older W25Q16JV note.

**Implications**
- AegisMem's ECC is software-managed; the NOR does not supply the project's claimed SECDED protection.
- The minimum endurance rating is not a prediction that every sector fails at exactly that count. It is a specified limit under defined test conditions; temperature, retention, cycling history and application write pattern matter.
- An interrupted program/erase operation makes the target region untrustworthy until it is erased and revalidated. Never infer that a sector is healthy merely because a read appears to return all 0xFF.
- The exact suffix is not automotive-qualified and has no stated longevity commitment. Treat it as a demonstrator component, not a production automotive selection.
- Add JEDEC ID and SFDP capability validation at boot; reject unknown geometry rather than assuming page/sector behaviour from a family name.

### 3.2 Current SPI FeRAM: RAMXEED MB85RS64T family

RAMXEED's MB85RS64T documentation lists 64 Kbit (8 KiB), SPI up to 10 MHz, 10^13 read/write cycles per byte and high data-retention figures dependent on temperature. The current board BOM uses the orderable suffix `MB85RS64TPNF-G-AME2`; the exact suffix/package/temperature grade must be checked against the exact orderable datasheet and distributor/manufacturer record before procurement.

**Implications**
- FeRAM is a sensible journal medium because it avoids NOR's erase-before-write constraint and offers very high write endurance.
- FeRAM is not infallible. A whole-chip, power, bus, controller or common-mode fault can invalidate all journal replicas.
- Three logical journal replicas on one FeRAM IC provide protection against some record-level corruption, not three independent physical failure domains.
- Journal writes still need framing, versioning, CRC, commit ordering, readback and cold-boot tests at every interruption boundary.
- A small 8-KiB journal is suitable for compact metadata, not for storing a full independent copy of every payload block.

### 3.3 Current reset/watchdog supervisor: TI TPS3828-33DBVR

TI lists the TPS3828-33DBVR as active, with a 3.3-V supervisor variant and open-drain active-low reset. The Rev O datasheet specifies a 0.9-s minimum, 1.6-s nominal and 2.5-s maximum watchdog timeout. Its listed temperature range is -40°C to +85°C.

**Implications**
- The supervisor can reset a stalled MCU; it does not identify a defective NOR sector or verify recovery data.
- The +85°C limit is below the NOR's +105°C rating. The board's usable temperature range is limited by the lowest-rated component and PCB/connector/assembly constraints, not by the flash alone.
- Watchdog timing must be measured on the assembled target, including worst-case erase, program, journal, retry, telemetry and recovery paths.
- Do not kick WDI from a low-level busy-poll loop. A watchdog that is refreshed while the recovery state machine is deadlocked is not detecting the failure it was intended to catch.

### 3.4 Timing-document discrepancy requiring correction

The current `docs/target-timing-budget.md` cites W25Q16JV-family timing values (0.4 ms typical / 3 ms maximum page program and 45 ms typical / 400 ms maximum sector erase). The current Rev B2-J BOM/README names W25Q16RVCNJM. The W25Q16RV datasheet values found in this review are 0.25 ms typical / 2 ms maximum page program and 30 ms typical / 240 ms maximum 4-KiB sector erase.

Do not silently substitute one family’s timing into another family’s budget. Reconcile the timing document against the exact MPN, datasheet revision, voltage and temperature conditions, and actual driver sequence. Record both the datasheet bound and measured target result.

## 4. Core engineering loopholes and design corrections

### 4.1 Logical redundancy is not independent redundancy

The active block and backup block are on the same NOR device. The journal replicas are on one FeRAM device. They also share the MCU, SPI bus, board, power source and firmware.

This protects against selected local data faults and selected journal-record faults. It does not protect against:
- complete NOR die failure;
- complete FeRAM die failure;
- shared SPI controller/bus short or stuck line;
- MCU reset/firmware defect;
- supply collapse or board-level damage;
- common-mode corruption from a faulty write path; or
- a malicious writer that can replace data and its CRC.

**Required wording:** “logical redundancy within the prototype storage subsystem,” not “independent backup” or “three independent hardware copies”.

**Next design improvement:** define failure domains explicitly. A later revision could place a minimal recovery manifest or signed recovery image in protected MCU internal flash, retain the journal in FeRAM, and keep payload replicas in NOR. A higher-reliability product could use a second physically independent storage device or module. This is a future architecture, not current capability.

### 4.2 Golden Core trust boundary

The README correctly says the 80-byte Golden Core is an integrity anchor, not an executable bootloader. It is currently associated with external NOR Block 0. If the same NOR device becomes unavailable, Block 0 cannot serve as a physically independent recovery authority.

**Required correction:** describe it as a protected logical integrity anchor only within the present demonstrator. For a production design, move the minimal recovery supervisor and expected root metadata into MCU internal flash/ROM or another independently protected domain. Specify write protection, update authority, version/rollback rules and recovery if the internal region itself fails.

### 4.3 Fault classification: transient error is not automatically a dead block

A corrected ECC event, CRC mismatch, timeout, SPI framing error, brownout during programming and repeatable stuck-at failure have different causes. Retiring a block after one transient event wastes spare capacity; retrying indefinitely on a genuinely defective block risks data loss and watchdog loops.

**Proposed fault state machine**
- **HEALTHY:** no outstanding integrity evidence.
- **SUSPECT:** one correctable or ambiguous event; preserve data, log evidence, perform bounded non-destructive reread.
- **DEGRADED:** repeated evidence or an uncorrectable event; stop allocating new critical data to the region and validate recovery source.
- **QUARANTINED:** recovery transaction has durably reserved a replacement and the source is no longer trusted for normal service.
- **RETIRED:** repeated safe diagnostics or program/erase/readback failure justify permanent exclusion.
- **FAIL_CLOSED:** no unique trusted journal state or no verified recovery source remains.

Do not run destructive checkerboard patterns on a live active block. If a destructive test is needed, run it only on an unallocated spare after durable intent and source preservation.

### 4.4 Recovery transaction must survive every reset point

The required ordering is:

`VERIFY_SOURCE → COMMIT_INTENT → RESERVE_SPARE → ERASE_SPARE → PROGRAM → READBACK_VERIFY → COMMIT_NEW_MAP → RETIRE_OLD`

The source and verified backup must remain intact until the destination and new mapping are committed. A reboot at any point must choose either the previous committed mapping or the new committed mapping—never a half-written mapping.

**Required tests**
- Inject power loss before and after every journal byte/commit-marker write.
- Inject power loss before, during and after NOR page program and sector erase.
- Reconstruct a fresh engine instance over retained NVM after each cut.
- Assert no boot selects an unverified destination.
- Assert no operation erases the only known-good copy.
- Test sequence-number wraparound, equal generations, half-range ambiguity, stale replicas and two-of-three quorum.
- Verify that a two-of-three journal quorum is only a record-level fault-tolerance property; separately test total FRAM failure and common-mode cases.

### 4.5 NOR geometry and recovery semantics

The W25Q16RV is not byte-overwritable memory. Programming is page-bounded; erase is sector-based; programming generally changes bits from 1 to 0 and erase returns the sector to 1s. A 256-byte logical payload does not imply a 256-byte physical erase unit. If each logical block shares a 4-KiB erase sector, the map and allocator must reserve and erase at sector granularity.

**Required implementation controls**
- Enforce page boundary and 256-byte page-program limits in the real driver.
- Enforce 4-KiB erase alignment and capacity bounds.
- Check WEL/WIP/status and device-specific error/status behaviour.
- Read back the full destination after programming.
- Treat interrupted erase/program sectors as suspect; erase again only after source and transaction state are safe.
- Record erase counts and use wear-aware allocation, but do not imply exact remaining life from a simple counter.
- Identify and reject incompatible JEDEC IDs, SFDP geometry and unsupported feature bits.

### 4.6 Watchdog and real-time feasibility

The 0.9-s minimum watchdog timeout is the timing constraint, not the 1.6-s nominal value. Datasheet maxima, retries, three journal replicas, serial logging, boot reconstruction and brownout behaviour all matter.

**Proposed policy:** service the watchdog only at explicit, bounded progress checkpoints after durable transaction state has been written and validated. Each checkpoint must advance a monotonic recovery phase; impose a maximum recovery deadline and retry budget. Do not let a loop refresh the watchdog without changing persistent or verifiable progress. If recovery cannot finish within the permitted time, transition to a defined reset/retry or fail-closed state.

Measure worst-case healthy and recovery cycle times with GPIO markers, logic analyser and UART logs. Use the 0.9-s minimum watchdog timeout, then include MCU clock tolerance and board-level timing margin; do not design to the nominal 1.6 s.

### 4.7 ECC and CRC are not a complete memory diagnostic

SECDED operates on protected codewords. CRC32C checks a larger data unit. Neither alone proves address-decoder integrity, SPI wiring integrity, controller correctness, data authenticity, or freedom from common-mode faults. CRC is not a cryptographic MAC.

**Proposed additions**
- Maintain separate counters for corrected ECC, detected double-bit ECC, CRC mismatch, timeout, status-register error, program verify failure and erase verify failure.
- Record address, logical block, syndrome, operation, reset cause, firmware version and device ID.
- Add an authenticated update/manifest mechanism if hostile modification or rollback is in scope.
- Keep fault-injection claims limited to the fault classes actually injected.

## 5. Innovation that is defensible—and how to make it stronger

### 5.1 Defensible current innovation

AegisMem's differentiator is not a new ECC code or new flash cell. It is a **policy-driven recovery supervisor** that connects:
- data integrity evidence;
- confidence-aware fault classification;
- backup trust validation;
- power-fail-safe transaction progress;
- persistent mapping recovery;
- wear-aware spare selection;
- task-priority-aware service degradation; and
- explicit fail-closed behaviour.

The system should expose the reasoning behind each transition. That is stronger than a black-box “self-healing” claim and makes it auditable.

### 5.2 High-value additions (proposed unless already implemented and tested)

| Priority | Addition | Why it improves the project | Acceptance evidence |
|---|---|---|---|
| P0 | Recovery state-machine invariant checker | Proves no mapping commit before destination verification and no erase of the last good copy | Exhaustive state-transition tests and power-cut replay |
| P0 | Fault taxonomy + confidence ledger | Avoids confusing transient, transport, power and permanent faults | Deterministic trace tests; each event maps to a documented state |
| P0 | Cold-boot recovery matrix | Demonstrates restartability, the core promise of persistent recovery | Fresh-engine reboot after every journal/NOR mutation boundary |
| P0 | Exact-MPN storage profile | Prevents unsafe assumptions about page size, erase size, voltage, timing and ID | Datasheet-derived profile plus JEDEC/SFDP boot checks |
| P1 | Wear-aware spare allocation | Avoids repeatedly consuming one spare and makes policy explainable | Distribution of erase counts under reproducible workloads |
| P1 | Recovery budget / watchdog governor | Connects recovery to real-time deadlines | Measured worst-case path and watchdog margin |
| P1 | Service diagnostic packet | Makes faults understandable to a repair technician without exposing raw internal state | UART export with event, address, code, counter, version and CRC |
| P1 | Data criticality and graceful degradation policy | Preserves critical functions while shedding optional work | Fault campaigns with explicit critical-task invariants |
| P2 | Independent failure-domain option | Addresses common-mode failure of NOR/FRAM replicas | Fault-injection tests with separate device/bus/power domain |
| P2 | Backend conformance suite | Makes portability real rather than a marketing phrase | Same test vectors pass on simulator and each supported physical backend |

### 5.3 Novelty statement suitable for judges

“AegisMem does not attempt to redesign memory silicon. It explores a firmware-level resilience layer for external embedded storage: it converts integrity events into an auditable recovery transaction, validates the source before relocation, persists the mapping decision so it can be reconstructed after reset, and preserves higher-priority services when spare capacity is limited. Its focus is the gap between detecting a memory error and making a safe, explainable system-level recovery decision.”

### 5.4 New project method: Temporal–Replica Corroboration (TRC)

**Status:** Implemented in the portable C engine and host simulator; 54/54 C core tests and the final 18/18-step integrated regression passed on 2026-12-30. This is not yet physical-HIL validated.

**Problem addressed:** A single SPI read that fails SECDED or the task-level CRC is evidence of an integrity anomaly, but it is not always sufficient evidence that the physical NOR region is permanently defective. A transient sampling disturbance, marginal signal edge or one-off transport-side corruption can make valid media look bad. Immediate retirement can waste a spare and unnecessarily degrade service.

**TRC decision sequence**

1. **Initial observation:** read the full raw codeword array and stored block CRC. Decode SECDED into local variables so the original raw observation remains available for comparison.
2. **Temporal corroboration:** only if SECDED reports an uncorrectable word or the task-level CRC fails, perform two additional complete reads of that same block.
3. **Observation disagreement:** if either confirmation read differs in any data word, ECC byte or stored block CRC, classify the result as READ_INSTABILITY. Record it in the fault ledger, return RECOVERY_PENDING, preserve the existing mapping, and perform no journal quarantine, spare allocation, erase or relocation during that cycle.
4. **Stable integrity failure:** if both additional reads exactly reproduce the first raw observation and the integrity check still fails, retain the original integrity error and continue through the existing verified-backup and transactional-relocation path.
5. **Transport error:** a timeout or bus error during confirmation remains a transport error. It is never re-labelled as a bad NOR block.
6. **Recovery-source corroboration:** the existing independent logical backup validation and journal-CRC check still gate relocation. TRC does not weaken those checks.

**Why this is a useful innovation:** TRC combines temporal consistency with replica-level recovery evidence. It separates “the read path did not give a stable observation” from “the same invalid media contents were reproduced repeatedly”. It applies the count/threshold and false-alarm-tolerance lessons of FDIR research to external NOR recovery, while retaining BISR's insistence on post-repair verification. It is an AegisMem-specific method contribution, not a claim to have invented repeated reads, ECC, FDIR or redundancy.

**Bounded cost:** the two extra full-block reads occur only after an integrity failure, not on every healthy access. With the current model's 1,200 µs full-block read estimate, the added nominal read work is about 2.4 ms on this exceptional path. This is a model estimate, not a measured STM32 time. The target ELF/stack checker was rerun after this change.

**Safety properties and limitations**
- An unstable sample cannot by itself mark a block DEAD or SUSPECT, increment erase counts, consume a spare, or change a logical mapping.
- A stable repeated integrity failure still cannot trigger destructive recovery until the backup has been validated and the journal transaction ordering is satisfied.
- Two matching reads are temporal corroboration, not two independent physical failure domains. A deterministic SPI wiring fault, controller fault or common-mode corruption could reproduce the same bad sample. A second die/bus/power domain or a separately validated bus diagnostic is still needed to address those common-mode cases.
- Persistent read instability can keep the task in a pending state. The health-gated watchdog must not be serviced indefinitely without progress; the target policy and bounded retry/reset behaviour remain part of timing and physical validation.

**Acceptance evidence**
- One-shot two-bit corruption of a returned read sample: engine defers recovery, preserves the healthy mapping and erase count, records READ_INSTABILITY, then returns to normal on a clean next cycle.
- Persistent two-bit media corruption: existing recovery tests still quarantine and relocate only after stable repeated observations and verified-backup checks.
- Persistent transport timeout/bus errors: remain transport failures and do not retire media.
- Regression: 54/54 C core tests and 18/18 integrated steps pass. No physical NOR/SPI claim is made.

## 6. Feasibility from different stakeholder perspectives

### Semiconductor and memory manufacturers
**What they care about:** exact part qualification, temperature and voltage margins, endurance/retention conditions, lot traceability, stable supply, datasheet-compliant command sequences, failure analysis and no unsupported claims about internal silicon repair.

**AegisMem response:** pin exact MPNs and datasheet revisions; use JEDEC ID/SFDP checks; record lot/date codes; preserve raw fault logs; avoid calling an industrial flash part automotive-qualified; provide a second-source profile only after full compatibility testing.

### OEM / embedded product manufacturer
**What they care about:** BOM cost, board area, power, boot latency, worst-case execution time, MCU compatibility, firmware maintenance, manufacturing test, update safety and warranty risk.

**AegisMem response:** keep the recovery engine portable; quantify flash/FRAM capacity overhead, CPU time, RAM/stack, average and peak current; define factory provisioning and end-of-line tests; provide a safe bypass/recovery mode; do not require cloud connectivity.

### Field technician / repair service
**What they care about:** whether a fault can be diagnosed, whether recovery is repeatable, whether the board can be replaced, whether logs are understandable and whether recovery can make the system worse.

**AegisMem response:** add human-readable fault codes and a compact service export; distinguish “corrected transient event” from “retired storage region”; preserve a service history; provide a documented recovery/replacement procedure. Do not hide every event behind a generic “self-healed” status.

### Consumer / end user
**What they care about:** data loss, unexpected reboot, service cost, device lifetime, privacy, availability and whether repair is affordable.

**AegisMem response:** explain what data can be recovered and what cannot; never promise zero data loss; preserve user data before destructive operations; avoid mandatory cloud accounts; make replacement and diagnostics local where possible.

### Indian deployment and manufacturing perspective
India's semiconductor strategy is expanding design, packaging, component manufacturing, R&D and talent development. That creates an opportunity for locally designed embedded reliability IP and local PCB assembly/testing, but it does not mean every memory IC in this prototype is domestically manufactured. The current NOR and FeRAM are named international-vendor parts; be transparent about import dependence and second-source risk.

For Indian industrial and consumer deployments, qualify the actual product for:
- high ambient temperature and enclosure heat soak;
- humidity/condensation and dust appropriate to the installation;
- conducted/radiated EMI and ESD at exposed connectors;
- brownout, repeated power cycling and supply transients;
- service-centre diagnostics and replaceable modules;
- procurement continuity, alternate MPNs and repair cost.

Do not use “India has unstable power” as a blanket assumption. Treat supply interruptions, brownouts and surges as test cases for the target installation. The present B2-J board is a 3.3-V NUCLEO carrier; its documentation explicitly prohibits 5-V application and notes that J7 is not a field-cable-rated interface without an external ESD array. It is a lab prototype, not a field-ready industrial product.

## 7. Market/use-case scope: where this can realistically fit

**Near-term demonstrator targets**
- industrial data loggers and condition-monitoring nodes;
- non-safety-critical sensor gateways;
- equipment configuration and calibration storage;
- local event/history storage in remote devices;
- educational and research platforms for fault-tolerant embedded storage.

**Not a current claim**
- safety-critical automotive control;
- medical life-support or therapy devices;
- aircraft/rail signalling;
- guaranteed recovery of MCU internal SRAM or internal program flash;
- compliance with ISO 26262, IEC 61508 or IEC 62304.

These domains require safety lifecycle evidence, hazard analysis, diagnostic coverage, FMEDA, independent review, component qualification and formal system validation. AegisMem has not established those.

## 8. India-specific supply-chain and manufacturing strategy

1. **Design in India, source transparently:** keep the C engine, test vectors, PCB design and manufacturing documentation open and reproducible; disclose imported semiconductor MPNs.
2. **Use a multi-source strategy:** define candidate NOR and FeRAM alternatives, but qualify each independently for voltage, page/sector geometry, command set, timing, endurance, retention, package and temperature.
3. **Design for assembly:** verify package land patterns against the exact manufacturer package drawing, stencil/reflow limits, solderability, test access, connector mating and DFM capabilities of the selected Indian/contract manufacturer.
4. **Design for repair:** use standard packages where practical, provide test points and service UART, document replacement/reprovisioning and preserve diagnostic logs.
5. **Avoid premature automotive positioning:** current W25Q16RVCNJM product data does not list automotive qualification or longevity support; the current FRAM/supervisor temperature limits also need application-level qualification.

## 9. Project-specific evidence gaps and documentation defects found

The repository contains valuable engineering evidence, but several documents are not synchronized. This directly weakens feasibility because judges can find contradictions.

| Finding | Evidence in repository | Required action |
|---|---|---|
| Current README identifies Rev B2-J, W25Q16RVCNJM, MB85RS64T and TPS3828-33 | `README.md`, `hardware/kicad/aegismem-nucleo-carrier-rev-b2j/README.md` | Treat these as the current design references |
| `docs/system-architecture.md` now names W25Q16RVCNJM, MB85RS64T, TPS3828-33 and Rev B2-J | Updated and aligned to current design | Preserve exact-MPN terminology in future edits |
| `docs/presentation-brief.md` now describes Rev B2-J, journal v3 and current evidence boundaries | Updated; still provisional until organiser PPT template is applied | Do not treat it as the official submission deck |
| `docs/target-timing-budget.md` now uses W25Q16RV Rev J timing limits; hardware measurements remain outstanding | Datasheet assumptions corrected; not physically measured | Re-run target timing measurements on assembled board |
| README reports 32/32 C tests and 28/28 virtual SPI checks; verification matrix and validation plan now point to CI run #100 | Latest run #100 is authoritative for software tests; older ARM/CAD records remain separately dated | Keep test counts tied to the exact successful commit and refresh target stack evidence after journal v3 |
| README says ARM target build was a prior recorded pass and not rerun in the latest audit; verification matrix reports ARM builds passed in a different checkpoint | Current files | State exact commit/date/toolchain for each build; rerun before submission if possible |
| No physical board assembly, current measurement, SPI waveform, watchdog timing, brownout test or runtime stack watermark | README and B2-J hardware README | Keep these as open physical validation gates |
| No exact MPN procurement/qualification sign-off | B2-J README | Verify manufacturer suffix, package, temperature grade, stock/PCN/longevity and approved alternate |
| No independent physical failure domain for NOR data replicas or FRAM journal replicas | Architecture and BOM | Document common-mode limits and propose a second-domain option |

The latest root README's evidence boundary is appropriately cautious. Preserve that discipline and reconcile the older docs before making a submission deck.

## 10. Practical validation ladder

### Gate A — Host/model correctness
- Strict C build, sanitizers and static analysis.
- Differential C/Python trace parity.
- Exhaustive journal byte-cut replay.
- Sampled NOR page/sector interruption replay.
- State-machine invariants and no-loss-of-last-copy properties.
- Sequence wrap, stale record, equal generation and quorum edge cases.

### Gate B — Target firmware
- Rebuild the exact STM32L432KC runtime and factory images with a pinned toolchain.
- Verify ELF sections, vector table, memory map, stack reservation and linker assertions.
- Measure actual stack high-water mark on the MCU.
- Verify JEDEC ID/SFDP, FRAM RDID and device geometry.

### Gate C — Electrical prototype
- Independent schematic/BOM/footprint/DFM review before fabrication.
- Assemble and inspect the B2-J board.
- Current-limited first power-up; measure rail voltage, ripple and current.
- Scope SPI clock/data/CS and watchdog/reset signals.
- Verify exact NUCLEO revision, PB3/D13 LD3 bridge SB15 state, and measured 2 MHz SCK edge.
- Confirm temperature rise and power budget.

### Gate D — Physical fault-injection HIL
- Controlled power cuts during NOR program and erase.
- Controlled reset during FRAM journal update.
- SPI line fault / device absent / stuck BUSY / wrong JEDEC ID.
- Repeatable stuck-bit or readback fault on an isolated test region.
- Verify cold boot, mapping, fail-closed behaviour and diagnostic log after each event.
- Repeat at voltage and temperature corners appropriate to the target product.

### Gate E — Product qualification
- Environmental, EMC, ESD, vibration and lifetime testing appropriate to the application.
- Manufacturing test coverage and traceability.
- Safety analysis and independent review if used in a safety-related product.
- Supply continuity and PCN/PDN lifecycle management.

## 11. Round 1 feasibility/innovation wording

**Feasibility — recommended wording**

“AegisMem has a working software recovery core, a defined STM32L432KC target architecture, external NOR/FeRAM device drivers, model-driven virtual SPI tests and a KiCad Rev B2-J carrier with clean recorded ERC/DRC results. The design uses commercially available components and a bounded 3.3-V SPI architecture. Its main feasibility risks are now explicit: no physical assembly or electrical HIL has been completed; exact component lifecycle/qualification and timing must be signed off; power-fail behaviour must be validated on real devices; and the current redundancy shares common hardware failure domains. The next stage is a staged prototype bring-up and power-cut campaign, not a claim of production readiness.”

**Innovation — recommended wording**

“AegisMem's innovation is a firmware-level, auditable recovery policy for constrained embedded storage. Rather than stopping at ECC detection or watchdog reset, it links integrity evidence to backup validation, durable transaction intent, block quarantine, verified relocation, persistent mapping recovery and priority-aware degraded operation. It deliberately fails closed when trust cannot be established. The project combines established techniques; its contribution is their integration, bounded recovery semantics and explicit treatment of failure evidence and service continuity.”

## 12. References (manufacturer, standards ecosystem and research)

1. STMicroelectronics, [AN5342 Rev 8 — ECC management for internal memories on STM32 MCUs, February 2026](https://www.st.com/content/st_com/en/technical-documents/an5342--how-to-use-error-correction-code-ecc-management-for-internal-memories-protection-on-stm32-mcus-stmicroelectronics.html).
2. STMicroelectronics, [AN4894 Rev 12 — EEPROM emulation on STM32 MCUs, July 2026](https://www.st.com/content/st_com/en/technical-documents/an4894-how-to-use-eeprom-emulation-on-stm32-mcus-stmicroelectronics.html).
3. STMicroelectronics, [AN4894: high-cycle data area and power-failure robustness](https://www.st.com/content/st_com/en/technical-documents/an4894-how-to-use-eeprom-emulation-on-stm32-mcus-stmicroelectronics_asset/chunk-003-topic-an4894-high-cycle-data-area-of-flash-memory.html).
4. Winbond, [W25Q16RVCNJM exact product page](https://winbond.com/hq/product/code-storage-flash/qspi-nor/w25q-rv/?__locale=en&partNo=W25Q16RVCNJM).
5. Winbond, [W25Q16RV datasheet (page, geometry and AC timing)](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8919/W25Q16RV.pdf).
6. RAMXEED, [MB85RS64T SPI FeRAM product family](https://www.ramxeed.com/products/feram/s3.html).
7. RAMXEED, [MB85RS64T datasheet](https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-17V-DS2v0-E.pdf).
8. Texas Instruments, [TPS3828-33DBVR product page and datasheet access](https://www.ti.com/product/TPS3828/part-details/TPS3828-33DBVR).
9. Renesas, [AN500A — NOR flash erase operation and interrupted-erase behaviour](https://www.renesas.com/en/document/apn/nor-flash-memory-erase-operation).
10. Infineon, [NOR Flash FAQ — interrupted program/erase and recovery guidance](https://community.infineon.com/t5/Knowledge-Base-Articles/NOR-Flash-FAQs/ta-p/255345).
11. Akshaya Raj et al., [A modular and scalable BIST–BISR framework for reliable testing and self-repair of synchronous SRAM arrays, Engineering Research Express, 22 July 2026](https://iopscience.iop.org/article/10.1088/2631-8695/ae8ab1/meta).
12. STMicroelectronics, [STM32L4/L4+ safety manual](https://www.st.com/resource/en/user_manual/um2305-stm32l4-and-stm32l4-series-safety-manual-stmicroelectronics.pdf).
13. Government of India, [India Semiconductor Mission — Semicon 2.0](https://portal.ism.gov.in/).
14. Press Information Bureau, [Semicon 2.0 and India's semiconductor ecosystem, 15 July 2026](https://www.pib.gov.in/PressReleasePage.aspx?PRID=2284796&lang=1&reg=37).
15. Press Information Bureau, [Electronics Components Manufacturing Scheme backgrounder, 17 September 2026](https://www.pib.gov.in/PressReleseDetailm.aspx?PRID=2311234&lang=1&reg=3).

---
**Review conclusion:** AegisMem has a credible prototype foundation. The strongest route to a better feasibility score is not to add unsupported claims; it is to close the cold-boot/power-cut evidence gaps, reconcile the exact MPN and timing data, make common-mode failure limits explicit, and complete physical HIL. The strongest route to a better innovation score is to demonstrate auditable, confidence-aware recovery and priority-preserving degradation with reproducible failure traces.


## 13. Code-level finding from the implementation review (2026-12-29)

A review of the actual C recovery path found a power-failure ordering defect in the critical-task spare-exhaustion path.

### Defect

When no unassigned spare remained, `shed_lowest_priority_task()` changed a lower-priority task to `TASK_SHED` in RAM and returned that task's former active block as a reclaimable candidate. The caller immediately passed the candidate to `write_and_verify_block()`, whose first operation is NOR erase. The shed decision had not yet been committed to the persistent FRAM journal.

A power interruption during that erase could therefore leave:
- the previous journal quorum still mapping the block as an active task;
- the physical NOR block partially erased; and
- a cold boot with a valid old mapping that points to damaged data.

This is a real transaction-ordering defect, not a presentation issue.

### Correction committed

The recovery engine now commits the updated task-shed state to the journal and requires a successful journal quorum before it permits the reclaimed active block to be erased or programmed. If the journal commit is interrupted or fails, the function returns without touching the reclaimed NOR block.

A regression test was added to:
1. provision persistent simulated NVM;
2. exhaust all unassigned spare blocks;
3. inject a fault in critical task 0;
4. force a power cut during the first replica write of the task-shed decision;
5. verify the reclaimed task's data, CRC and erase count remain unchanged; and
6. reconstruct the old mapping from the surviving journal quorum.

**Code locations:** `c_core/src/aegismem_engine.c`, `tests/test_c_core.c`.
**Relevant commits:** engine fix `5e3740dfcb9925b1db7c6ea0eb799975a7e0a7aef982ca7c5d70f35a326e786f`; regression test `1b7da77751e70557e16c5cbe6f18949fff260302b1b1991eb12ddc43faeacf98`; test registration `f029837cc0983d5ea28ed9bf9763b61acc8d00a11d4e2436921f024f5c2e4c94`.

**Verification status:** the source and regression test are committed. The CI run associated with the regression-test commit was cancelled by subsequent pushes before completion; therefore this specific new regression is **not yet recorded as passing**. A fresh non-cancelled workflow run is required before calling the correction verified.

### Why this matters to the project

This correction strengthens the actual safety property behind the innovation claim: a block formerly owned by a live task is not eligible for destructive reuse until the service-shedding decision is durable. It demonstrates the value of reasoning about recovery as a transaction with ordering invariants, not as a sequence of successful function calls.

## 14. Updated manufacturer constraints — exact part-level limits

### W25Q16RVCNJM (Winbond W25Q16RV)

The exact Winbond product page identifies the selected suffix as 16 Mbit, 2.7–3.6 V, -40°C to +105°C, SOP-8 150 mil, and lists no built-in ECC, no automotive grade/status and no longevity date. The W25Q16RV Revision J datasheet specifies 256-byte pages, 4-KiB sector erase, 0.25 ms typical / 2 ms maximum page-program time and 30 ms typical / 240 ms maximum 4-KiB sector erase time. The datasheet's AC-characteristic notes include design/characterisation guarantees and stated test conditions; use the exact current manufacturer PDF and procurement suffix for sign-off.

The physical driver uses 20 ms page-program and 600 ms sector-erase software timeouts. These are deliberately conservative software timeout limits, not nominal flash operation times and not evidence of real hardware latency. The code comments have been corrected to reference the RV timing limits.

### MB85RS64TPNF-G-AME2 (RAMXEED MB85RS64T)

The exact orderable suffix is listed in the manufacturer datasheet's marking examples for the 8-pin SOP 150-mil package. The MB85RS64T datasheet specifies 8,192 × 8 bits, 10 MHz maximum SPI, 10^13 read/write operations per byte, 10-year data retention at +85°C, 1.8–3.6 V and -40°C to +85°C. This is a more defensible retention statement than a generic claim of "very long retention".

### TPS3828-33DBVR (Texas Instruments)

TI lists this orderable part as active, catalog grade, -40°C to +85°C, with an open-drain reset output and a 0.9-s minimum / 1.6-s nominal / 2.5-s maximum watchdog timeout. TI's current product page showed an out-of-stock state at the time it was checked; availability is a point-in-time procurement observation, not a permanent lifecycle conclusion. Obtain a current distributor/manufacturer quote and check approved alternates before BOM release.

### System temperature implication

The current memory/supervisor combination has a component-rated intersection of -40°C to +85°C, not +105°C, because the MB85RS64T and TPS3828-33DBVR are limited to +85°C. This is a component rating intersection, not a validated ambient operating range for the complete PCB. Board-level thermal rise, connector, solder, passives and enclosure derating still require evaluation.

## 15. Additional 2026 research and how it changes the novelty boundary

- Raj et al., 2026, IOP *Engineering Research Express*, demonstrate a March-test BIST and spare-row BISR flow for synchronous SRAM, including post-repair verification. This reinforces that test + spare remapping + re-verification are established concepts in embedded SRAM.
- The 2026 IEEE European Test Symposium paper on REBISR and in-page fault scrambling studies coordinated ECC and physical spare usage for NAND flash. It shows that even the ECC/spare-allocation relationship is an active research area; AegisMem should not claim a novel ECC/spare scheme.
- Goffman-Vinopal, *Electronics* (15 October 2026), studies bounded post-failure recovery for clustered upsets in interleaved SRAM and emphasizes independently protected metadata before write-back. Its memory technology and recovery model differ from AegisMem's external SPI NOR, but it is relevant to the general principle that a plausible repair candidate must not be treated as proof.
- Daxer, Nopel and Sigl, IEEE Open Journal of the Solid-State Circuits Society (2026), evaluate authenticated memory integrity and correction-as-a-search on FPGA. This highlights an important boundary: CRC detects accidental corruption but does not authenticate data against a malicious or compromised writer. AegisMem currently does not claim adversarial integrity.

These papers are not direct product competitors: SRAM BIST/BISR, NAND flash controller repair, interleaved SRAM upset recovery and external SPI NOR firmware remapping solve different physical problems. Their relevance is to establish the prior art and stop AegisMem from overstating novelty.

## 16. New acceptance invariants for the next test campaign

The following should become automated assertions, not just design prose:

1. **No destructive reuse before durable shedding:** if a lower-priority active block is reclaimed, at least two journal replicas must decode to the new task-shed mapping before NOR erase begins.
2. **Last-known-good preservation:** a recovery operation never erases the only data copy that has passed ECC and end-to-end integrity validation.
3. **Mapping atomicity:** after any injected power cut, cold boot selects either the previous committed map or a new committed map; never a partially written map.
4. **Destination-before-map:** a new active mapping is committed only after full destination readback and integrity validation.
5. **No false independence:** test reports describe TMR as logical record-level redundancy on one FeRAM die, not three independent hardware copies.
6. **Unknown device rejection:** an unapproved NOR JEDEC ID or unsupported geometry must prevent destructive provisioning/recovery.
7. **Bounded retry:** no persistent error path can refresh the watchdog indefinitely without advancing an observable recovery phase.
8. **Explicit failure:** when quorum or trusted payload is absent, the system reports fail-closed/journal-corrupt rather than inventing a mapping.

Items 1–4 are directly relevant to the current C engine and host fault model. Items 5–8 require additional tests or implementation work before they can be marked closed.

## 17. Source links added in this update

- Winbond, W25Q16RV Revision J datasheet (2026): https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8919/W25Q16RV.pdf
- Winbond exact W25Q16RVCNJM product specification: https://winbond.com/hq/product/code-storage-flash/qspi-nor/w25q-rv/?__locale=en&partNo=W25Q16RVCNJM
- RAMXEED, MB85RS64T datasheet DS501-00051-3v2-E: https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v2-E.pdf
- TI, TPS3828-33DBVR product and datasheet page: https://www.ti.com/product/TPS3828/part-details/TPS3828-33DBVR
- ST, AN5342 Rev 8 (February 2026): https://www.st.com/content/st_com/en/technical-documents/an5342--how-to-use-error-correction-code-ecc-management-for-internal-memories-protection-on-stm32-mcus-stmicroelectronics.html
- ST, AN4894 EEPROM emulation and power-failure robustness: https://www.st.com/content/st_com/en/technical-documents/an4894-how-to-use-eeprom-emulation-on-stm32-mcus-stmicroelectronics.html
- Raj et al., 2026 BIST–BISR paper: https://doi.org/10.1088/2631-8695/ae8ab1
- 2026 IEEE ETS REBISR paper: https://doi.org/10.1109/ETS69887.2026.11591696
- Goffman-Vinopal, 2026 bounded-residual SRAM recovery: https://doi.org/10.3390/electronics15204738
- Daxer, Nopel and Sigl, 2026 memory confidentiality/integrity: https://doi.org/10.1109/OJSSCS.2026.3693201
- Government of India, Semicon 2.0: https://www.pib.gov.in/PressReleasePage.aspx?PRID=2284784&lang=1&reg=20
- Government of India, Electronics Components Manufacturing Scheme: https://www.pib.gov.in/FactsheetDetails.aspx?ModuleId=16&NoteId=151016&id=151016&lang=1&reg=5


## 18. Implementation update — persistent wear accounting

The first target-backend audit found that the allocator's optional `get_erase_count` callback was implemented by the simulator but `NULL` in the physical STM32 storage adapter. As a result, the previous target fallback returned zero for every candidate and effectively chose by block order. Calling the whole system wear-aware would have overstated the physical implementation. The current policy uses persistent journal counters on both backends.

This has now been changed in the C engine:

- `aegis_fault_map_t` carries 16 saturating 32-bit per-block erase-intent counters.
- Journal wire format is now version 3, 192 bytes per slot. The six FRAM slots consume 1,152 bytes of the 8-KiB device (14.06%).
- The allocator reads the persisted counters from the fault map on both simulator and physical backends.
- Factory provisioning counts the initial erase of each provisioned block in the map before the first journal commit.
- Before each runtime relocation erase, the engine increments the candidate's counter and requires a successful journal quorum before issuing the NOR erase.
- If power fails after the counter commit but before erase starts, the count may be one higher than the number of completed erase operations. This conservative over-count is intentional. It prevents a possibly-started erase from being lost from persistent wear history.
- Counters saturate at 4,294,967,295. The allocator excludes free candidates at or above the selected W25Q16RV minimum 100,000 P/E-cycle limit. This is a conservative policy threshold, not a remaining-life estimator or proof of physical wear state.

**Compatibility:** journal v3 is not backward-compatible with v1 or v2 records. Because the carrier has not been assembled or field-provisioned, the current prototype can require fresh factory provisioning. A future deployed product must add a transactional v1/v2→v3 migration or a documented service re-provisioning flow before upgrades are permitted.

**New regression coverage:** a C test seeds unequal wear counters, confirms that the least-worn free block is selected, verifies the counter increments before erase, and reloads the counter from persistent journal state using a fresh engine object.

## 19. Historical verification after journal v2 integration (superseded)

The first CI run on the v2 change compiled the strict C99 core, passed the Python regression suite, and passed the new C core tests. It then exposed a stale fixed-offset assertion in the firmware-driver test: the test still flipped byte 127 as the commit marker, although v2 moved the marker to bytes 156–159. The test has been updated to corrupt byte 159. A subsequent full CI run is required before this integration is marked closed.

The relocation power-cut test was also updated to cut after three quarantine-replica writes and three erase-intent-replica writes, at the NOR erase operation itself. This preserves coverage of a genuinely torn erase under the new transaction order.


The follow-up CI run after updating the fixed commit-marker offset reached the C core suite and reported 31 passed / 1 failed. The single failure was a stale assertion in the cold-boot power-cut test: the injected stuck-at mask had been strengthened from 0xFF to all 64 bits, but the persistence assertion still expected the old 0xFF mask. The regression is being aligned to the injected fault value. The new persistent-wear selection test and the reclaimed-block pre-shed-commit test both passed in that run. Do not treat the then-current journal-v2 integration as closed until the next full workflow succeeds.


## 20. Historical journal v2 software verification record (superseded by v3)

The interim journal-v2 changes were validated by GitHub Actions run #100 at commit `d1b99550e6807f9a25bbc6f7ad0c7efd431f65bdb8887da9b18d859ffcd36a44`:

- C99 core tests: **32 passed, 0 failed**.
- Python unittest discovery: **51 tests run, 0 failures, 1 skipped** because the archived M2 dataset was unavailable.
- Cross-platform engineering validation: **13 passed, 0 failed, 0 skipped**.
- Default and NUCLEO target-integration host driver profiles: passed.
- Model-driven virtual SPI HIL: passed.
- Release manifest integrity: passed.
- M2 FFI harness: two-trial ABI smoke test passed; this is not the full archived M2 reproduction.

The v2-era regressions for pre-erase durable task shedding and persistent wear-aware spare selection both passed. The journal-v2 integration was closed for the host/virtual-HIL scope at that commit. It is not the current v3 verification record.

**Still open:** ARM runtime/factory images and stack analysis must be rebuilt after the map/journal structure change. Physical assembly, electrical measurements, real power-cut HIL, watchdog timing and environmental qualification remain unperformed. Software CI does not close these physical feasibility gates.


## 21. Device-profile and timing consistency update

The runtime device profile previously labelled JEDEC ID `EF 40 15` as `W25Q16JVSSIQ` and retained JV timing limits (3 ms page program / 400 ms sector erase), while the current Rev B2-J BOM names `W25Q16RVCNJM`. This was a genuine manufacturer-profile inconsistency. It is resolved by distinguishing the two RV options: the standard non-M/Q RV device returns EF 40 15, while the RV-M option returns EF 70 15. The selected W25Q16RVCNJM is the M option; device_profiles.c and the HIL mock now select EF 70 15 for that BOM MPN. JEDEC ID still does not prove the full order code or lot.

The profile now names the current BOM part and uses W25Q16RV Rev J limits: 2 ms maximum page program and 240 ms maximum 4-KiB sector erase. The target-integration profile test now asserts the exact profile MPN and both timing fields.

**Important identity limitation:** JEDEC ID is a device-family identifier, not a complete orderable-part/lot/grade certificate. The profile's matching ID cannot independently prove the package suffix, temperature grade, automotive status or manufacturing lot. The exact MPN must remain controlled by the BOM, procurement records and receiving inspection. Winbond's exact product page lists W25Q16RVCNJM at 2.7–3.6 V, -40°C to +105°C, SOP-8 150 mil, with no built-in ECC, no automotive grade/status and no longevity date. Do not describe the part as automotive-qualified.

The timing budget has been recalculated for journal v3 and the 2 MHz SPI1 profile. A 192-byte FRAM journal record plus readback requires 391 SPI bytes: 1.564 ms per replica and 4.692 ms for a three-replica commit, before GPIO/software overhead. A relocation to a verified-erased spare avoids the erase-intent commit; a programmed spare still requires quarantine, erase-intent and mapping commits. Combined with NOR sector-erase/page-program maxima and the 250 ms loop delay, this is an analytical budget, not a measured watchdog-margin result. The complete health/recovery cycle still requires physical timing capture.


## 22. Follow-up audit: wear-accounting and evidence consistency

### Persistent erase-intent accounting is not full wear levelling

The current counter policy selects the least-erased eligible *free spare* using persistent 32-bit counters and excludes candidates at or above the selected part's 100,000-cycle minimum. It does not rotate live data proactively, rebalance every sector in the 2-MiB array, estimate remaining physical life, or implement a general flash translation layer. Describe it as **wear-aware spare selection**, not full static/dynamic wear levelling.

The Winbond W25Q16RV datasheet states a minimum 100,000 program/erase cycles and more than 20-year data retention under its stated conditions. The current prototype maps only 16 of the 512 available 4-KiB sectors (64 KiB of a 2-MiB device) to 16 logical blocks. The logical payload capacity is only 4 × 256 B active task data plus 4 × 256 B backups (2 KiB), while the reserved 16-sector physical region consumes 64 KiB. This is intentionally conservative for a small demonstrator, but it is not a capacity-efficient general storage manager. Future work should generalise the map to a larger sector pool and benchmark the metadata/boot-time cost before claiming product-level scalability.

### FeRAM endurance is affected by reads

RAMXEED states that MB85RS64T endurance is 10^13 total read/write operations per byte at +85°C. Its FAQ explicitly explains that FeRAM reads count toward the endurance budget because the read process is destructive and internally rewrites the data. The current journal load/verify path therefore consumes read endurance as well as write endurance. The number is extremely high for the current low-rate journal workload, but any service-life estimate must count both operations, hot metadata addresses, temperature and actual polling/boot frequency. Do not describe FeRAM reads as unlimited.

### Manufacturer selection and qualification boundary

Winbond's exact W25Q16RVCNJM page lists industrial production status, -40°C to +105°C, SOP-8 150 mil, no built-in ECC, no automotive grade/status and no committed longevity date. A product-family JEDEC ID is not proof of the exact suffix, lot or grade. Keep receiving inspection and BOM control as explicit manufacturing requirements. The selected memory and supervisor combination remains limited by the +85°C MB85RS64T/TPS3828 rating.

The W25Q16RV datasheet states minimum 100k P/E cycles; this is a component specification, not a guarantee that the whole board or application reaches 100k cycles. The system's conservative erase-intent counter can over-count after a journal commit but before erase. It cannot detect all latent media degradation or replace actual read-disturb, retention and endurance qualification.

### Physical manufacturing and consumer implications

- **OEM/manufacturer:** require exact MPN and alternate approval, traceable lot/date codes, MSL/reflow handling, solderability, stencil/reflow profile, AOI, X-ray where warranted, ICT/flying-probe coverage, board-level functional test and serialized firmware/configuration. The FRAM datasheet recommends programming after reflow; pre-reflow programmed data may not be guaranteed. Factory provisioning must therefore occur after assembly/reflow.
- **Field service:** provide an unambiguous fault code, failed block, relocation count, remaining spare count, firmware version and journal health; provide a service path for FRAM/NOR replacement and factory reprovisioning. Do not hide fail-closed states behind automatic resets.
- **Consumer/operator:** the value is reduced avoidable downtime and controlled degradation, not a promise of no data loss. A failed metadata device, MCU, shared SPI bus, power rail or board-level fault remains a common-mode outage. Provide a clear data export/backup and replacement policy.
- **India deployment:** ECMS and Semicon 2.0 strengthen the national electronics manufacturing/design ecosystem, but they do not make this imported NOR/FeRAM/supervisor BOM locally sourced. The practical India proposition is local firmware, PCB design/assembly, test fixtures, repairability and supply-chain diversification—not a claim of indigenous semiconductor fabrication. Qualification must be tied to the intended sector and environment (industrial, consumer, automotive); ambient heat, dust, humidity, brownout, surge, ESD and service logistics need application-specific tests.

### Current implementation limits after journal-v3

1. Journal format v3 is not backward-compatible with v1 or v2; require factory reprovisioning on this unassembled prototype and add transactional migration before any deployed upgrade.
2. Persistent wear counters cover the 16 mapped logical sectors only and use 32-bit conservative erase-intent counts. Spare allocation excludes counters at or above the selected part's 100,000 P/E-cycle minimum. They are not measured device erase counters or a life prediction.
3. Journal v3 changes target RAM usage. The old 240-byte target engine / 112-byte map / 3,524-byte stack figures are superseded until the ARM target is rebuilt.
4. The experiment harness queries the compiled C library for the current six-slot journal wire footprint (1,152 bytes); regenerate and re-commit experiment outputs before using any plot or summary.
5. No physical board has been assembled; physical erase counts, power-cut behavior, watchdog margin, thermal performance and electrical margins remain unverified.

### Additional verified source material

- RAMXEED MB85RS64T FAQ: read cycles count toward total read/write endurance because readout rewrites the cell: https://www.ramxeed.com/faq/
- RAMXEED MB85RS64T datasheet: endurance at +85°C and retention conditions: https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v2-E.pdf
- Renesas, *NOR Flash — Data Retention and Endurance*: temperature, rest periods, refresh and wear levelling considerations: https://www.renesas.com/en/document/apn/nor-flash-data-retention-and-endurance
- Winbond W25Q16RV datasheet: minimum 100,000 P/E cycles and >20-year data retention under datasheet conditions: https://cdn.ozdisan.com/public/product/assets/W25Q16RV.pdf
- Winbond technical FAQ: unstable SPI NOR reads may result from supply instability during programming, unexpected power loss during erase, or damaged flash; decoupling placement and power integrity matter: https://www.winbond.com/hq/support/faq/technical/?__locale=en
- IPC-A-610J contents: assembly acceptability is distinct from PCB fabrication and process requirements: https://www.ipc.org/TOC/IPC-A-610J_TOC.pdf
- Government of India PIB, ECMS progress: https://www.pib.gov.in/FactsheetDetails.aspx?ModuleId=16&NoteId=151016&id=151016&lang=1&reg=5
- Government of India PIB, Semicon 2.0: https://www.pib.gov.in/PressReleasePage.aspx?PRID=2284796&lang=1&reg=3


## 23. Journal v3: align wear accounting with the NOR endurance specification

The interim v2 counter saturated at 65,535, below the selected W25Q16RV datasheet's minimum 100,000 program/erase cycles. It would stop distinguishing wear before the component's specified minimum endurance boundary. The challenge branch now uses 32-bit persistent erase-intent counters and journal format v3.

- Sixteen 32-bit counters are serialized in bytes 110–173.
- Bytes 174–183 are reserved; CRC32C is at bytes 184–187; commit marker at bytes 188–191.
- Each journal record is 192 bytes. Six FRAM slots consume 1,152 bytes (14.06%) of 8 KiB.
- The allocator excludes any free or reclaimed candidate at or above the selected W25Q16RV minimum 100,000 P/E-cycle threshold.
- A new regression reaches that threshold on all spare candidates and the reclaimable optional task block, injects a critical fault, and requires explicit fail-closed behaviour without another erase.

These are **erase-intent counts**, not silicon telemetry. The count is durably incremented before erase, so power loss after the journal commit but before erase may conservatively over-count. It cannot measure latent retention loss, read disturb, or prove exact physical erase cycles.

The v3 wire format is not backward-compatible with v1 or v2. Fresh provisioning is acceptable only for this unassembled prototype. Any deployed update requires a transactional migration and rollback plan.

**Timing impact:** a 192-byte FRAM record plus readback requires 391 SPI bytes at 2 MHz (1.564 ms lower bound per replica, before GPIO/software overhead). Three replicas require at least 4.692 ms per journal commit. Two commits for a blank pre-erased spare require at least 9.384 ms of FRAM wire time; a nonblank spare adds the durable erase-intent commit for at least 14.076 ms. These lower bounds exclude NOR operations, ECC/CRC, polling and the main-loop delay. The TPS382x 0.9-s minimum timeout is an analytical constraint only; physical timing is still required.

**Target RAM impact:** the fault-map C structure is expected to be 176 bytes and the target engine approximately 304 bytes, based on the previous target baseline plus the larger map. Re-run the ARM target size probe, ELF/map build and stack analysis before quoting current MCU resource figures.

**Sources:** Winbond W25Q16RV datasheet (minimum 100,000 P/E cycles): https://cdn.ozdisan.com/public/product/assets/W25Q16RV.pdf. RAMXEED MB85RS64T endurance/read accounting: https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v2-E.pdf and https://www.ramxeed.com/faq/.


## 24. Historical v3 verification record — superseded by section 27

The current `challenge` HEAD `32a128f5af7521e3e965b06180d1175bf5046e8d2d08048444092f6a6a6b1d5b` passed GitHub Actions run #109: https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52424100348

- Strict C99 core regression suite: **33 passed, 0 failed**.
- Python unittest discovery: **51 tests, 0 failures, 1 skipped** because the archived M2 dataset was not available in the CI workspace.
- Cross-platform engineering validation: **13 passed, 0 failed, 0 skipped**.
- STM32L432 default-profile and NUCLEO-L432KC host driver profiles: passed.
- Model-driven virtual SPI HIL using actual firmware drivers against stateful NOR/FRAM models: passed.
- Rev B2-J release manifest integrity: passed.
- The experiment harness compiled the current C library and reported host fault-map size **176 bytes**, target journal wire footprint **1,152 bytes**, and FRAM capacity **8,192 bytes**. These are host-ABI and wire-format sizes, not physical measurements.
- Reproducible simulation/plots completed in CI. They remain software-model evidence, not hardware reliability or measured latency.

The new wear-threshold regression passed: after all free candidates and the shed task's reclaimable block reach the selected NOR's 100,000-cycle minimum threshold, the engine does not bypass the limit through emergency reclaim; it quarantines the worn block and reports critical-task fail-closed.

**Still unverified:** ARM-target structure probe/ELF/stack rebuild after v3, physical assembly, electrical bring-up, measured power, real power-cut HIL, watchdog timing margin, thermal/environmental testing, manufacturing qualification and field reliability. CI success does not close these gates.


## 25. Confidence-aware recovery policy implementation record — historical test counts superseded by section 27

The earlier recommendation to distinguish transient and permanent fault evidence has now been implemented in `c_core/src/aegismem_engine.c`, with regression coverage in `tests/test_c_core.c`.

### Policy now executed by firmware

| Evidence | Classification | Action |
|---|---|---|
| SECDED corrects a single-bit codeword error AND block CRC32C matches expected task CRC | Transient / SUSPECT | Persist SUSPECT; recover from validated backup; relocate to verified spare; keep source excluded but not marked permanently DEAD |
| SECDED double-bit detection | Uncorrectable integrity failure | Permanent quarantine path |
| CRC mismatch or uncorrectable storage read | Storage integrity failure | Permanent quarantine path or explicit fail-closed if backup cannot be verified |
| Power cut after SUSPECT and erase intent are durable | Interrupted recovery | Cold boot resumes from SUSPECT journal state |

The SUSPECT status is conservative. It does not assert the physical cause is radiation or that the error is guaranteed transient; a weak cell can also produce a correctable error. AegisMem does not yet requalify/reuse SUSPECT blocks.

### Transaction order

`INSPECT → SECDED_CORRECT → CRC_CONFIRM → JOURNAL_SUSPECT → VERIFY_BACKUP → JOURNAL_ERASE_INTENT → ERASE_SPARE → PROGRAM_SPARE → READBACK_VERIFY → JOURNAL_NEW_MAP`

The original source remains the committed mapping until the destination has passed readback verification and the new map has reached journal quorum. A reset before that point leaves the source mapping intact and the transaction resumable.

### Regression results

The C99 core suite now has 36 tests, including:
- `test_correctable_single_bit_is_suspect_not_permanent_failure`
- `test_cold_boot_resumes_suspect_scrub_after_power_cut`

Connected Windows run r3: **12 passed, 0 failed, 1 skipped** across the standard runner. The single skip is the incomplete legacy H-03 pin-map path, which is explicitly not counted as a pass. This is host/simulation evidence; physical power-failure behaviour is still unverified.

### Research basis and distinction

ST AN4894 Rev 12 documents CRC-based corruption detection, recovery after asynchronous reset/power failure, and page-level recovery logic for STM32 EEPROM emulation. It also warns that ECC does not reliably identify interrupted program/erase operations by itself. AegisMem's implementation is not a replacement for AN4894 and does not claim a new ECC technique; the implemented distinction is the system policy that uses corrected-codeword plus independent block-CRC evidence to choose a persistent SUSPECT state and a backup-based, journaled scrub transaction.

Reference: ST AN4894 Rev 12, July 2026: https://www.st.com/resource/en/application_note/dm00311483.pdf


## 26. Evidence status after M2 provenance recovery work

The benchmark audit on 2026-12-29 found that the historical DLL expected at SHA-256 `095d82b8...` is absent from the current worktree, the second worktree checked, reachable Git history, unreachable Git objects and the available GitHub Actions artifacts. The tracked 1,800-row and 900-row CSV hashes also differ from the historical hashes cited in earlier reports. The historical 900-row semantic comparison is not verified from the current checkout.

A separately versioned source-built campaign now exists under `results/m2/current_source_2026-12-29/`. It runs each trial through all bounded health cycles while the engine reports `AEGIS_ERR_RECOVERY_PENDING`, distinguishes explicit fail-closed from a hard crash, and does not count pending-bound exhaustion as success. Its compiler, source, binary and dataset hashes are recorded in `build_manifest.json`. This is a new baseline, not a reproduction of the missing historical DLL.

The older `docs/research-and-gap.md` draft has been replaced with a corrected evidence-bound summary. Numerical power/cost claims, arbitrary 12-fault tolerance, independent TMR and physical 0xAA/0x55 diagnostic claims are not accepted without new measured evidence.

The current M2 source-built results show equal 100% recovery success for AegisMem and the software dual-bank baseline on the five recoverable scenarios, but AegisMem incurs roughly 11.5?19x higher model-derived p95 recovery time and additional journal/erase operations. The differentiator is transactional power-cut integrity and recovery policy, not faster recovery. See the M2 audit report for the per-scenario measurements and evidence limits.


## 27. Authoritative verification snapshot — 2026-12-29

This section supersedes historical CI counts and target-resource caveats in sections 19–25. Its test and target figures are from the validated software baseline below; two follow-up commits after that baseline only refreshed documentation and the M2 harness module docstring. The latest branch's own CI run must finish before calling the newest HEAD green. This does not establish physical hardware readiness.

**Repository / validation state**
- Branch: `challenge`.
- Validated software commit: `95398f8cd6ae58d1d94cf8134bf5b12b149525c97e5126edca411a402a27f650` (`ci: clarify current-source M2 provenance step`).
- Validation run: [52476721993](https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52476721993) — completed successfully, including both host validation and ARM target-build jobs.
- Follow-up commits refreshed this feasibility snapshot and clarified the M2 harness docstring; they did not change executable code. Their new branch CI runs were queued when this section was refreshed.

**Current automated evidence**
- Strict C99 core suite: 40 passed, 0 failed.
- Python regression suite: 73 passed, 0 failed, 1 skipped. The skip is the historical-artifact test whose original archived DLL is unavailable; it is not counted as a pass.
- Cross-platform engineering validation: passed.
- Current-source M2 artifact-manifest verification: passed.
- Complete-health-cycle M2 FFI smoke test: passed.
- Systematic C-engine fault campaign: passed.
- Rev B2-J evidence-gated power-budget/common-cause checks: passed.
- Experiment-artifact regeneration and verification: passed.
- ARM NUCLEO-L432KC ELF build, target structure budgets, linker sections, forbidden-symbol checks and static stack-chain analysis: passed.

**Latest ARM static resource report**
- `aegis_engine_t`: 304 / 320 bytes.
- `aegis_fault_map_t`: 176 / 192 bytes.
- `.text`: 15,340 bytes.
- `.bss`: 164 bytes.
- `.golden_core`: 80 bytes.
- Static worst-case stack estimate: 3,828 / 8,192 bytes; calculated margin 4,364 bytes.

These are build and static-analysis figures. They do not replace physical runtime stack-watermark measurement.

**Current M2 evidence**
- The new source-built campaign contains 1,800 and 900 trials, archived with a compiler/source/binary/dataset hash manifest.
- Both archived campaigns replayed locally against the exact source-built DLL and matched parsed rows, summaries and reports.
- Across five recoverable scenarios, AegisMem and the software dual-bank baseline each recorded 100% verified recovery in the tested model. The campaign therefore does not establish a recovery-success advantage over dual bank.
- AegisMem's modeled p95 recovery is approximately 140–273 ms versus 12.1–14.6 ms for the dual-bank model, with additional journal commits and erase operations. These are simulator outputs, not MCU timing.
- The deliberately unrecoverable active-and-backup-corrupt scenario produced hard crashes in the current campaign; it did not demonstrate recovery from loss of every trusted payload copy.
- The historical DLL expected at SHA-256 `095d82b8dff07a765e51c0e8a1b2e83ca01c8bec1c9e4b51a93e694a32cf5cc6` remains unavailable. The historical 1,800-row byte-hash mismatch and 900-row semantic comparison remain unresolved. The current-source campaign is a separate baseline, not a repair of the historical provenance chain.

**Open engineering gates**
1. Correct and verify exact MPN/datasheet revision timing in the NOR driver and simulator; the timing budget currently states RV values but still asks for simulator-constant reconciliation.
2. Measure complete worst-case health-cycle time against the minimum TPS3828 watchdog timeout and tolerance on the assembled board.
3. Perform physical power interruption during NOR program/erase and FeRAM journal updates; compare reboot behaviour with the simulator model.
4. Measure SPI signal integrity, power rail transients/current, reset/WDI timing and runtime stack watermark.
5. Complete independent Gerber/drill/BOM/MPN/connector/DFM review before fabrication.
6. Execute thermal/environmental and endurance tests appropriate to the intended application.

**Engineering verdict:** software architecture and CI are substantially more mature, with repeatable host evidence and a reproducible current-source M2 baseline. The design is still a prototype candidate, not a hardware-validated or manufacturing-released product. The strongest innovation claim remains the bounded integration of verified-source relocation, persistent recovery intent, quorum repair, wear-aware spare policy and task-criticality-aware fail-safe behaviour. Do not claim faster recovery, superior success rate to dual bank, independent TMR, safety certification or field reliability.

**Additional firmware finding — watchdog progress gate:** The software policy now snapshots the persistent logical recovery map around each engine tick and permits WDI on `AEGIS_ERR_RECOVERY_PENDING` only when meaningful map state advances. Sequence/CRC-only churn is rejected. Host tests cover valid transitions and stuck-pending rejection; target integration tests are being extended to the same API. This is not an all-critical-tasks-healthy proof and does not validate the assembled supervisor timing. The physical TPS3828 WDI/RESET waveform, timeout tolerance and worst-case recovery-cycle margin remain open hardware gates. See [watchdog progress-gate audit](audit/watchdog-progress-gate-2026-12-29.md).

## 28. Current B2-J circuit-level feasibility update � 2026-12-29

**Current GitHub source baseline:** challenge at c2eb2df575ccff80391d7296ada9d77b1b6bc2fe2d5b4830dad702284ee88d2f.
**Working tree:** changes described in this section are local and uncommitted in the separate working copy D:\Development\AegisMem-Spice. The original local checkout was not modified. No commit or push was made.

### Circuit simulation result

The new simulation/spice/ testbench runs through the ngspice shared library bundled with KiCad 10.0. The KiCad-to-SPICE verifier checks eight component values, nine net memberships, the B2-J revision, and the firmware's 2 MHz SPI/low-speed GPIO profile before running. The current matrix reports 17/17 model checks passed.

| Test group | Result | Interpretation |
|---|---:|---|
| 3V3 source resistance | 4/4 corners | Minimum rail 3.1967 V at the 5 ohm assumed source-resistance corner; above the 3.00 V maximum TPS3828 falling threshold |
| Supervisor threshold/reset | 5/5 corners | 2.86/2.93/3.00 V threshold sweep; 120.2/200.3/300.0 ms release-delay corners |
| WDI bias | 1/1 | 1 kOhm yields 0.190 V; 10 kOhm yields 1.900 V, between the guaranteed low and high thresholds |
| Watchdog timing envelope | 3/3 | Abstract timer crosses 0.9/1.6/2.5 s; 500 ms falling-edge servicing keeps the healthy timer below all three |
| SPI edge/loading | 3/3 | 2 MHz; 20/40/80 ohm driver and 50/20/5 nH trace corners all remain within the chosen -0.30 to 3.60 V pin envelope and the stricter FRAM 0.2/0.8 VDD input thresholds |
| MISO contention negative test | 1/1 | Deliberately overlapping both chip selects produces 33.0 mA in the illustrative 50 ohm-per-driver model; firmware must enforce chip-select mutual exclusion |

The rail result uses three 100 nF capacitors, a 5 mA assumed background load, a 15 mA NOR program/erase pulse, a 0.8 mA FRAM current envelope and a provisional 25 uA supervisor VDD placeholder. The TPS3828's 25 uA supply-current maximum is specified with WDI/MR/outputs unconnected; it is not a guaranteed bound for the populated driven-WDI condition. The model and report state this limitation.

### Firmware adjustment from the circuit review

The firmware selects low GPIO speed (OSPEEDR=00) for the 2 MHz SPI1 bus. Rev A uses PA5/PA6/PA7; the B2-J NUCLEO profile uses PB3/PB4/PB5 and leaves the legacy PA pins disconnected from SPI. ST DS11451 Rev 4 Table 59 specifies low-speed I/O up to 5 MHz at 50 pF and up to 25 ns rise/fall at 50 pF. The 2 MHz bus is within that specification. The SPICE test uses a 25 ns edge envelope.

This is a datasheet-supported firmware configuration improvement. It is not a measured physical waveform. The change still needs target build/CI review and oscilloscope verification at both memory pins.

### Power-budget correction

The firmware SPI profile is 2 MHz, not the 1 MHz stated in older timing notes. The MB85RS64T current entry is now 0.8 mA maximum at 10 MHz, used as a conservative upper envelope for the 2 MHz bus. The updated known-load peak subtotal is 30.244547 mA, or 0.10888 W at 3.6 V.

The power review now has a **conditional complete-node design-envelope PASS** for one explicit operating mode: NUCLEO-L432KC powered through USB CN1, SB1 OFF, successful enumeration, AegisMem as the only shield and no J7 external loads. ST UM1956 Rev 6 §7.4.1/Table 4 limits the NUCLEO-32 plus shield to 300 mA in this profile; USB-IF permits VBUS up to 5.5 V. The conservative complete-node input envelope is therefore 1.650 W, leaving 0.350 W below the 2.000 W requirement. This includes the NUCLEO target, ST-LINK, onboard conversion losses and AegisMem carrier; the carrier subtotal must not be added a second time.

This is not a measured pass. The estimator now reports design_envelope_status = PASS_CONDITIONAL, but retains physical_measurement_status = INCOMPLETE and pass_claim_permitted = false until calibrated complete-node average/peak measurements exist for idle, nominal, recovery and worst-case modes. The envelope is invalid for VIN, external +5 V/+3V3, USB charger without enumeration, changed SB1, extra external loads or modified NUCLEO power circuitry. The project must state USB CN1/SB1 OFF/no-extra-load as its bounded demonstration configuration. MCU peripheral current, NOR 2 MHz read current, TPS3828 driven-WDI supply current and carrier leakage remain unknown at the component-model level, but they do not invalidate the external USB interface ceiling while the documented configuration is respected.

### Innovation and feasibility conclusion

The strongest innovation claim remains the system-level integration of evidence-based fault classification, verified recovery-source selection, durable transaction intent, write/readback/verify relocation, cold-boot transaction reconstruction and health-gated watchdog policy. ECC, CRC, journaling, spare-block remapping, watchdogs and fault injection are established methods; the project should not claim to have invented them.

Technical feasibility is credible for a bounded demonstrator: the selected parts are COTS, the data geometry is understood, the 2 MHz SPI profile is below both memory devices' maximum interface rates, the journal fits in the 8 KiB FeRAM, and software/virtual-device/circuit models can be run reproducibly.

Product feasibility is not established. Remaining gates include physical assembly, real regulator/source-impedance characterization, oscilloscope SPI measurements, reset/WDI timing, full recovery-cycle timing against the 0.9 s minimum watchdog timeout, real NOR/FeRAM power-cut tests, complete-node power measurement and common-mode fault handling. The three logical journal replicas still share one FRAM die; the NOR active/backup/Golden Core regions share one NOR die; MCU, power and SPI remain common cut sets.

### Reproduction and artifact location

Run:

~~~powershell
python simulation\spice\verify_netlist.py
python simulation\spice\run_spice.py
python scripts\run_all_tests.py --with-kicad --with-spice
~~~

Raw data, summary, plots and report are under results/spice/. The new .github/workflows/spice-validation.yml installs ngspice on Ubuntu, runs the same matrix and uploads the result artifact. That workflow has been authored locally but has not run on GitHub because these changes have not been pushed.

**Evidence boundary:** 17/17 means the specified behavioural SPICE test cases met their scripted checks. It does not mean the physical carrier passed, that the assumed parasitics match the PCB, or that AegisMem is manufacturing-ready.

### Component sourcing gate

The exact Winbond W25Q16RVCNJM ordering code is listed by DigiKey as an active 16-Mbit, 8-SOP SPI NOR part, but the distributor listing reports it as not normally stocked and a 32-week manufacturer lead time. Winbond's product notice identifies W25Q16RV as the replacement family for W25Q16JV. RAMXEED's official product list includes the exact MB85RS64TPNF-G-AME2 industrial 64-Kbit FeRAM, rated for 10 MHz SPI and -40 to +85 C. This confirms the part selections are real order codes, but it does not prove immediate stock. Before fabrication, obtain written supplier confirmation, verify the delivered top-mark/JEDEC ID and keep any alternate package/part under an explicit engineering change.

### Firmware compilation evidence for the GPIO-speed change

The modified system_stm32l432.c compiled to an ARM Cortex-M4 Thumb object using the locally installed Clang cross-target with -ffreestanding, C99, -Wall, -Wextra, -Werror, -Wshadow and -Wconversion. The full GNU Arm Embedded link was not rerun because arm-none-eabi-gcc is not installed on this PC. Host firmware-driver tests and the full repository test runner passed; retain the existing ARM-target CI build as the final linked-image gate.


## 29. Complete-node power design envelope — 2026-12-29

The power estimator and Rev B2-J manifest now include an explicit external-input envelope, rather than relying solely on the carrier 3.3 V subtotal.

- **Power entry:** NUCLEO-L432KC CN1 USB VBUS/GND.
- **Nucleo configuration:** SB1 OFF (300 mA profile), successful enumeration.
- **Attached load:** NUCLEO-L432KC plus AegisMem carrier only; J7 external loads disconnected.
- **Manufacturer limit:** ST UM1956 Rev 6 §7.4.1/Table 4 states the NUCLEO-32 board and shield are limited to 300 mA in this mode.
- **Voltage ceiling:** USB-IF USB 2.0 VBUS ECN maximum 5.5 V.
- **Calculated input envelope:** 5.5 V × 0.300 A = **1.650 W**.
- **Margin to 2 W:** **0.350 W**, or 17.5% of the limit.
- **Estimator status:** PASS_CONDITIONAL for the design envelope; physical complete-node compliance remains INCOMPLETE.

This is a manufacturer-interface-limit argument, not a measured result. The 300 mA value applies to the complete NUCLEO board and shield, so it includes the target MCU, ST-LINK, regulator losses and AegisMem carrier. The 0.1089 W carrier-only subtotal is diagnostic and must not be added to the 1.650 W complete-node envelope. External VIN, external +5 V, +3V3, USB charger without enumeration, changed SB1 state, added loads or modified board power paths are outside the conditional pass.

References:
- ST UM1956 Rev 6, §7.4.1/Table 4: https://www.st.com/resource/en/user_manual/dm00231744-stm32-nucleo32-boards-mb1180-stmicroelectronics.pdf
- USB-IF USB 2.0 VBUS maximum-voltage ECN: https://www.usb.org/sites/default/files/USB20_32_BC12_Drop_Droop_1_4_1.pdf

Physical validation still requires a calibrated power analyzer at CN1 and captures for idle, nominal, recovery and worst-case modes, including uncertainty and peak-current bandwidth. Until those readings exist, pass_claim_permitted remains false.

## 30. Implementation delta and research references — 2026-12-30

### What is implemented versus still proposed

| Research-review item | Current status | Evidence / limit |
|---|---|---|
| Application record read/write API | Implemented | Portable engine API and transactional update regression. |
| Fault taxonomy and bounded confidence ledger | Implemented in software | Correctable ECC, integrity faults, backup-invalid and read-instability events; ledger is bounded RAM history, not persistent lifetime history. |
| Cold-boot recovery and journal quorum | Implemented in model/firmware path | Host power-cut and cold-boot campaigns; real NOR/FeRAM interruption testing is still absent. |
| Exact-MPN device profiles | Implemented for selected NOR/FRAM/supervisor IDs | Boot rejects unsupported IDs/geometry; SFDP-driven arbitrary part support is not claimed. |
| Wear-aware spare allocation | Implemented | Chooses the least-erased eligible free spare and enforces the configured endurance guard; counters are not a remaining-life predictor. |
| Recovery-budget/watchdog governor | Partially implemented | Health-gated checkpoints and DWT reporting exist; physical worst-case timing is unmeasured. |
| Service diagnostic events | Partially implemented | UART event output and compact telemetry exist; persistent lifetime counters and authenticated remote commands are incomplete. |
| Priority-aware degraded operation | Implemented in the engine | Critical-task fail-closed and lower-priority task shedding have host regressions; product safety analysis is not done. |
| Independent NOR/FRAM failure domains | Not implemented | Replicas share device, SPI bus, MCU and supply. |
| Backend conformance on a second physical MCU | Not implemented | Host, virtual SPI and STM32 target builds exist; second physical target is not validated. |
| Temporal–Replica Corroboration (TRC) | Implemented in portable C and simulator | Active, backup, background scrub and cold-boot instability regressions pass; no physical SPI sampling validation yet. |
| Physical B2-K improvements | Partially implemented | WDI R11/R2 is a separate CAD candidate. Bulk/SPI probe/MISO bias, J7 protection and routing/assembly simplification remain open. |

### Current software evidence for TRC

- C core: **54 passed, 0 failed**.
- Final integrated repository runner: **18 passed, 0 failed, 0 skipped**.
- Runner covers strict C99 builds, E-02 layout checks, STM32L432 host integration, NUCLEO profile, UART lab profile, Python tests, HIL mock, virtual SPI HIL, Rev B2-J manifest verification, KiCad ERC/DRC/pin map and SPICE.
- These are software/model results. They do not validate physical NOR sampling margin, real board timing or watchdog waveform.
- Runtime and factory ARM ELFs were rebuilt after the complete TRC call-site changes. GNU Arm 15.2.1 ELF/stack checks pass; worst reviewed call chain remains 3,820 B of 8,192 B, leaving 4,372 B static margin. Runtime watermark still needs hardware measurement.

### Targeted research references

1. Hsiao, Chen and Wu, “Built-In Self-Repair Schemes for Flash Memories,” IEEE TCAD, 2010. https://doi.org/10.1109/TCAD.2010.2049051
2. Song, Bloom and Parmer, “SuperGlue: IDL-Based, System-Level Fault Tolerance for Embedded Systems,” DSN 2016. https://www2.seas.gwu.edu/~parmer/publications/dsn16sg.pdf
3. Smith and Rixner, “Surviving Peripheral Failures in Embedded Systems” (Phoenix), USENIX ATC 2015. https://www.usenix.org/system/files/conference/atc15/atc15-paper-smith.pdf
4. “Hardening a RISC-V Softcore for Embedded Aerospace Applications in SRAM-based FPGA,” IEEE SBCCI 2024. https://doi.org/10.1109/SBCCI62366.2024.10703996
5. “Self-repair of embedded systems,” Engineering Applications of Artificial Intelligence, 2004. https://doi.org/10.1016/j.engappai.2003.11.009
6. “Self-repairing hardware architecture for safety-critical cyber-physical-systems,” IET CPS, 2019. https://doi.org/10.1049/iet-cps.2019.0022
7. “Enhancing transient fault tolerance in embedded systems through an OS task level redundancy approach,” FGCS, 2018. https://doi.org/10.1016/j.future.2018.04.049
8. “Online diagnosis and recovery: On the choice and impact of tuning parameters,” IEEE TDSC, 2007. https://doi.org/10.1109/TDSC.2007.70215
9. NASA TechPort, “Autonomous Coordinated Operations Response Network for Fault Detection, Isolation, and Response” (ACORN), updated 2026. https://techport.nasa.gov/projects/112914
10. NASA Software Engineering Handbook, HR-37 Fault Recovery. https://swehb.nasa.gov/spaces/SWEHBVD/pages/171508207/HR-37%2B-%2BFault%2BRecovery
11. Cai et al., “Read Disturb Errors in MLC NAND Flash Memory,” DSN research summary. https://arxiv.org/abs/1805.03283
12. “Visual Self-healing Modelling for Reliable Internet-of-Things Systems,” 2020. https://pmc.ncbi.nlm.nih.gov/articles/PMC7302539/

**Research conclusion:** surveyed literature already contains memory BISR, ECC/scrubbing, TMR, component micro-reboot, peripheral checkpoint/rollback, adaptive FDIR, count-threshold diagnosis, and flash translation/wear-management. AegisMem's defensible novelty is narrower: a constrained external-NOR recovery supervisor fusing repeated raw-read consistency, ECC/CRC integrity, backup validation, durable relocation intent and priority-aware degradation. TRC improves fault attribution but does not solve common-mode failure or create independent redundancy. A paper/patent novelty search and formal comparison are still required before claiming scientific or patent novelty.

## 31. Direct audit of every recommendation in fixes.txt

The table below maps the recommendation section of the supplied fixes.txt to the current repository evidence. “Implemented” means there is code or a verified CAD artifact; “partial” means only part of the recommendation exists; “deferred” means deliberately not implemented because the safety trade-off or scope is not justified yet; “not done” means there is no implementation or physical evidence.

### 31.1 Architecture and features

| fixes.txt recommendation | Current disposition | Evidence and engineering decision |
|---|---|---|
| Real application interface | **IMPLEMENTED** | aegis_engine_read_record and aegis_engine_write_record provide the fixed-size application data API; atomic spare-backed update regression passes. The task map carries generation/version state, but the record payload itself is not self-describing. |
| Graded fault classification | **PARTIAL — strengthened by TRC** | Transport retries, correctable-ECC thresholds, backup validation and TRC distinguish unstable reads from stable integrity failure. No pattern-based rehabilitation test for an already-retired region is implemented; a dead region is not silently returned to service. |
| Minimal safe mode in MCU flash | **PARTIAL** | The diagnostic safe loop executes from MCU flash, records fault context in retained NOLOAD state, reports over UART and services the watchdog. A separate signed recovery bootloader and persistent reset-attempt budget are not implemented. |
| Promote backup to active, rebuild backup later | **DEFERRED** | Direct promotion would remove the second valid copy until background reconstruction completes. The current copy-to-spare path spends more time and writes but retains the old verified backup until the new active mapping is committed. Promotion needs a separately proved degraded-redundancy state machine and measured evidence that the latency benefit justifies the exposure. |
| Reduce journal writes by merging final state into mapping commit | **DEFERRED** | Multi-phase journal commits deliberately preserve restart points around quarantine, spare preparation, copy verification and map publication. Fewer writes are not automatically safer; merge only after formal transaction-state proof and exhaustive cut-point campaign. |
| Relocate executable code and run it from SRAM | **NOT IMPLEMENTED / OUT OF CURRENT SCOPE** | The project relocates data records, not executable firmware. Code repair needs position-independent signed images, a trusted bootloader, relocation/ABI rules, SRAM execution and a protected recovery image. The 80-byte MCU golden anchor is not a recovery firmware image. |
| Self-describing records with task ID and generation | **PARTIAL** | Task identity and generation/version state exist in mapping/journal metadata, but the on-media application record has no independent task-ID/generation header. A lost journal cannot currently be rebuilt solely by scanning records. |
| On-change/delta telemetry and authenticated commands | **PARTIAL** | Compact CRC-protected telemetry sends on status change with a one-second heartbeat; timestamped events and test-only UART fault injection exist. Authenticated field commands such as clear-block or upload-patch are not implemented and should not be exposed without an authentication/update threat model. |
| Stream ECC/CRC to reduce stack and reclaim sector space | **PARTIAL** | Firmware is heap-free and static stack analysis reports a 3,820 B worst reviewed chain against an 8,192 B reservation (4,372 B margin). Some block buffers remain stack-resident; streaming is not required to meet the static bound, but runtime watermark measurement remains required. Re-derive the 4 KiB sector packing claim from the actual physical layout. |
| Health-trend reporting | **PARTIAL** | Per-block fail counts, correction counters, scrubbing and wear-aware spare selection exist. Persistent trend history, retention/read-disturb trend model and remaining-life estimator do not. Do not label this predictive maintenance. |

### 31.2 PCB and hardware recommendations

| fixes.txt recommendation | Current disposition | Evidence and engineering decision |
|---|---|---|
| Breadboard first | **NOT DONE** | No physical board/breadboard bring-up has been evidenced. Do not imply firmware has been tested on real NOR/FRAM hardware. |
| Correct keyed mounting and USB-end marking | **PARTIAL** | B2-J/B2-K connector geometry and pin mapping are checked in CAD and USB-right orientation is documented. A 1:1 print, real NUCLEO mating test and physical keying review remain. |
| PB3/PB4/PB5 default-friendly SPI | **IMPLEMENTED IN CAD/FIRMWARE** | SPI1 uses PB3/PB4/PB5 and the carrier verifier confirms J1.14/J1.15/J2.15; old PA5/PA6/PA7 pads are disconnected. PB3 LD3/SB15 electrical loading still needs scope validation. |
| Debug access: WDI isolation, SPI header and 3V3 current link | **PARTIAL** | B2-K has removable R11 0R in series with WDI and MCU-side 47 kOhm R2; ERC/DRC/parity and pad-map checks pass. SPI probe header and 3V3 current-measurement link are still absent. |
| Bulk power and exposed-header protection | **NOT DONE** | B2-K still lacks bulk capacitor, SPI probe access, MISO bias and J7 series/ESD/pull-up protection. These remain P3-3 and P3-4. |
| Useful fault injection and MOSFET power cut | **PARTIAL** | Software fault injection is available in the UART lab profile and simulator. A MOSFET-switched physical supply/power-cut rig is not built. |
| Compact placement and routing | **NOT DONE** | B2-K has clean DRC but still carries long-route, dense-placement and hand-assembly concerns in P3-5. DRC-clean is not the same as optimized or DFM-approved. |
| Separate failure domain in MCU flash | **NOT IMPLEMENTED** | The MCU golden anchor is only 80 bytes and is not a full data replica. Internal flash shares MCU silicon, reset, supply and failure environment; it is not an independent controller/die. A full second copy needs reserved space, endurance/update policy, boot integrity and common-mode analysis. |

### 31.3 Compatibility and portability

| fixes.txt recommendation / target | Current disposition | Evidence and engineering decision |
|---|---|---|
| Portable storage descriptor for geometry and write/erase semantics | **PARTIAL** | Storage interface separates engine and physical backend, but block count, block size, journal geometry and several NOR assumptions remain compile-time constants. |
| Second physical target (G4/U5/H5, ESP32, RP2040, F4) | **NOT DONE** | STM32L432KC is the only physical target configuration. Other CPU-family builds or headers are not proof of a validated board port. |
| No-FRAM backend using append-only NOR journal | **NOT IMPLEMENTED** | Current journal depends on FRAM overwrite semantics and replica quorum. A NOR-only backend needs append-only log, sector rotation, torn-record recovery and endurance analysis. |
| MRAM/FRAM as main storage | **NOT IMPLEMENTED** | Current physical geometry and relocation semantics are NOR-specific. The generic interface is a starting point, not proof of backend compatibility. |
| Arbitrary SPI NOR using SFDP | **PARTIAL** | Selected device IDs/profiles are validated for chosen parts. Generic SFDP discovery and broad part qualification matrix are not implemented. |

### 31.4 Further verification recommendations

| fixes.txt verification item | Current disposition | Evidence / missing evidence |
|---|---|---|
| QEMU/Renode real-binary boot test in CI | **PARTIAL** | A QEMU/Unicorn investigation exists; a reproducible CI boot-to-main test for the current physical backend is not a release gate. |
| DWT cycle counting | **IMPLEMENTED IN FIRMWARE; PHYSICAL MEASUREMENT OPEN** | DWT CYCCNT metrics report engine-step and health-loop timing. No STM32 board capture has measured worst-case boot, provisioning and relocation. |
| Logic analyser on SPI/WDI/NRST | **NOT DONE** | Requires B2-K probe access and a physical board. |
| Catch all 25 historical mutants | **PARTIAL** | New negative tests and TRC regressions increase coverage; the exact 25-mutant campaign has not been rerun against final source. |
| Engine through virtual SPI board | **IMPLEMENTED** | Model-driven virtual SPI HIL runs through the physical-HAL abstraction and requires valid telemetry. It remains a model, not a physical bus measurement. |
| Randomized fault and nested power-cut fuzzing | **PARTIAL** | Power-cut boundary campaigns and M2/M3 simulations exist. Random placement across every task, burst/intermittent faults and nested random cut schedules are not complete. |
| Equal-storage N-copy+ECC benchmark | **NOT DONE** | Existing M3 comparisons are not an equal-capacity/equal-storage baseline. No superiority claim should be made until the baseline is implemented and rerun. |
| Independent reference model | **NOT DONE** | Several verifiers share engine assumptions or reference data. A separately implemented oracle is still needed to reduce circular validation. |
| MOSFET power-cut rig, hundreds of cycles | **NOT DONE** | No physical power-cut measurements. |
| Brownout sweep near supervisor threshold | **NOT DONE** | SPICE is behavioural simulation; no programmable-supply sweep exists. |
| Whole-node power measurement | **NOT DONE** | Existing power numbers are estimates/partial sums, not calibrated whole-board measurements. |
| 1:1 NUCLEO print and mechanical fit | **NOT DONE** | CAD geometry checks do not replace a physical fit test. |
| Multi-day soak test | **NOT DONE** | No long-duration physical soak evidence. |
| Datasheet-derived mock IDs | **PARTIAL** | Selected NOR/FRAM profiles and HIL mocks were corrected to the chosen part IDs. Broad vendor-independent profile tests remain. |

### 31.5 Roadmap disposition

- **Step 1 — bootability:** software blockers P0-1, P0-2, P0-4 and P0-6 are addressed in code/build tests. Physical boot still pending.
- **Step 2 — timing:** ECC/CRC optimizations and DWT telemetry are implemented; the 600 ms/900 ms hardware timing acceptance criterion remains unmeasured.
- **Step 3 — mechanical/connector layout:** CAD orientation and pin mapping checks pass; 1:1 and real mating checks remain.
- **Step 4 — submission narrative:** research/novelty/feasibility review is expanded, but final presentation must cite only current evidence.
- **Step 5 — recovery policy:** most core policy defects have regressions; common-mode redundancy, timing and physical fault behaviour remain.
- **Step 6 — application API and fault injection:** implemented in portable engine and UART lab profile; the test path is not a field command interface.
- **Step 7 — breadboard bring-up:** not started/evidenced.
- **Step 8 — tests and CI:** expanded substantially; full historical 25-mutant closure and equal-storage baseline remain.
- **Step 9 — PCB revision:** B2-K is a separate CAD candidate with WDI isolation and passing ERC/DRC/map checks; it is not fabrication-approved.
- **Step 10 — physical validation:** not started/evidenced.
- **Step 11 — documentation and second target:** documentation improved, but second physical target and one-command current-status generation remain incomplete.

### 31.6 Feasibility verdict

- **Software feasibility: high for the current bounded data-recovery scope.** The portable engine, transactional journal, ECC/CRC, HIL model, fault injection and TRC compile and have host regression evidence. The 8 KiB static stack reservation retains 4,372 B margin in the reviewed call-chain model.
- **Hardware feasibility: plausible but not yet demonstrated.** Selected STM32L432KC, NOR, FRAM and TPS3828 are COTS parts; B2-K WDI isolation is CAD-verified. No fabricated board, measured SPI margin, physical watchdog waveform, brownout or power-cut evidence exists.
- **Research/innovation feasibility: credible as a project contribution, not yet a proven scientific first.** TRC is a concrete project method with executable tests. Its contribution is a decision gate combining temporal raw-read consistency with replica/transaction evidence. It must be compared experimentally against single-read quarantine, retry-only policy and a fair N-copy+ECC baseline.
- **Cost feasibility: incomplete.** BOM has manufacturer part numbers, but no verified current priced BOM, supplier availability check or fabrication quote.
- **Safety/claim boundary:** AegisMem must not be described as an independent redundant computer, autonomous code-repair system, predictive-maintenance system or physically validated self-healing board. Its demonstrated scope is a software/model-backed external-memory recovery manager with a CAD candidate.

### Additional primary references for implementation comparison

13. littlefs project documentation — copy-on-write power-loss resilience, dynamic wear levelling and bad-block handling. https://github.com/littlefs-project/littlefs
14. Zephyr Project NVS documentation — append-oriented sector storage, metadata CRC and sector rotation. https://docs.zephyrproject.org/latest/services/storage/nvs/nvs.html
15. STMicroelectronics AN4894 Rev 12 (July 2026) — STM32 EEPROM-emulation page swapping, wear levelling, power-failure recovery and real-time constraints. https://www.st.com/content/st_com/en/technical-documents/an4894-how-to-use-eeprom-emulation-on-stm32-mcus-stmicroelectronics.html
