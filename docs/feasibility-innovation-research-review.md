# AegisMem Feasibility and Innovation Research Review

**Review date:** 2026-12-29  
**Baseline:** `challenge` at `277c8c12a912e3437faeacf5ea98fa1614f700e463fe77b2c8581fc426021000`  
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

TI lists the TPS3828-33DBVR as active, with a 3.3-V supervisor variant, open-drain active-low reset and a nominal 1.6-s watchdog timeout. Its listed temperature range is -40°C to +85°C.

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

A 1.6-s nominal watchdog is a component feature, not proof that every recovery sequence fits inside 1.6 s. Datasheet maxima, retries, three journal replicas, serial logging, boot reconstruction and brownout behaviour all matter.

**Proposed policy:** service the watchdog only at explicit, bounded progress checkpoints after durable transaction state has been written and validated. Each checkpoint must advance a monotonic recovery phase; impose a maximum recovery deadline and retry budget. Do not let a loop refresh the watchdog without changing persistent or verifiable progress. If recovery cannot finish within the permitted time, transition to a defined reset/retry or fail-closed state.

Measure worst-case healthy and recovery cycle times with GPIO markers, logic analyser and UART logs. Use the minimum watchdog timeout over specified tolerance/voltage/temperature, not just the nominal 1.6 s.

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
| `docs/system-architecture.md` still names W25Q16JV and describes Rev A | Current file content | Update to B2-J and exact MPNs, or label it historical |
| `docs/presentation-brief.md` still describes Rev A 80 × 60 mm, four layers, W25Q16JV, MB85RS64V and TPS3823 | Current file content | Do not use it for the submission; replace with a B2-J-aligned brief |
| `docs/target-timing-budget.md` uses W25Q16JV-family timing values | Current file content | Recalculate against W25Q16RVCNJM datasheet revision and measured target timing |
| README reports 30/30 C tests and 28/28 virtual SPI checks; `docs/verification-matrix.md` reports different suite totals; `docs/validation-plan.md` says the latest C compile/experiments are pending | Current files contain different checkpoints | Establish one dated authoritative verification run and link raw logs/JSON |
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
- Verify exact NUCLEO revision and SB16/SB18 states.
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
