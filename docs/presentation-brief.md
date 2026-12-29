# AegisMem — current technical presentation brief (provisional)

**Status:** Technical content aligned to challenge branch Rev B2-J as of 2026-12-29.  
**Important:** This is not the official Design Hacks Round 1 PPT template. Transfer content into the organiser's exact template only after checking its required slide count, headings, layout and submission instructions.

## One-sentence proposition

AegisMem is a firmware-managed resilience layer for external embedded storage that detects selected integrity faults, validates a recovery copy, durably records recovery decisions, quarantines and relocates recoverable data, and explicitly degrades or fails closed when recovery resources are insufficient.

## What the project is — and is not

- **Is:** a C99 storage-recovery engine, STM32L432KC integration, SPI NOR payload storage, SPI FeRAM journal, host/virtual-SPI test environment and KiCad Rev B2-J carrier.
- **Is not:** a self-repairing memory IC, an on-die SRAM BISR implementation, an AI repair engine, a universal internal MCU flash repair tool, or a production-qualified safety subsystem.
- **Novelty boundary:** ECC, CRC, replication, journaling, block remapping, BIST/BISR and wear levelling are established techniques. The contribution claimed is their auditable system-level orchestration under a constrained MCU recovery policy.

## Recommended slide-content map

### 1. Problem and use case
- Problem: a watchdog reset can restart the MCU but cannot make a persistently defective storage address safe.
- Scope: selected external non-volatile data regions in non-safety-critical embedded nodes.
- Show one failure loop: fault → reset → same faulty mapping → repeated failure.

### 2. Existing methods and the gap
- ECC corrects/detects errors within its codeword; it does not by itself recover a full application data block.
- CRC detects accidental corruption but does not correct or authenticate.
- BIST/BISR repairs embedded SRAM rows/columns in silicon; NAND FTLs already manage ECC, bad blocks and wear levelling.
- AegisMem focuses on firmware-level recovery decisions for external SPI NOR, with durable metadata and service policy.

### 3. System architecture
- STM32L432KC / NUCLEO-L432KC.
- Winbond W25Q16RVCNJM SPI NOR, 2 MiB.
- RAMXEED MB85RS64TPNF-G-AME2 SPI FeRAM, 8 KiB.
- TI TPS3828-33DBVR supervisor/watchdog.
- Rev B2-J 2-layer carrier, 62.1 × 48.1 mm.
- Explain common-mode limitations: NOR and FRAM share MCU, SPI bus, PCB and supply; three logical journal replicas on one FRAM die are not three independent devices.

### 4. Recovery policy
Use the actual order and explain the safety condition at each step:
1. Detect and classify integrity evidence.
2. Verify the backup with SECDED and CRC32C.
3. Persist quarantine/recovery intent.
4. Choose a spare using current allocator policy.
5. Erase/program and read back the destination.
6. Commit the new mapping only after destination verification.
7. Preserve last known-good data and report degraded/fail-closed state when needed.

### 5. Transaction safety improvement
- A code review found that the critical spare-exhaustion path could reclaim a lower-priority task's active block before persisting the task-shed decision.
- The engine commits the shed decision before destructive reuse.
- Regression tests inject power loss during the shed-decision commit and verify that the old active data is not erased.
- A separate test checks least-worn spare selection from persistent counters and verifies that the count survives fresh controller reconstruction.
- Both tests pass in the latest 32/32 C suite (CI run #100).

### 6. Hardware feasibility and exact constraints
- NOR: W25Q16RV, 256-byte page, 4-KiB sector, tPP 0.25 ms typical / 2 ms max, tSE 30 ms typical / 240 ms max (datasheet Rev J).
- FeRAM: MB85RS64T, 8 KiB, 10 MHz max SPI, 10^13 read/write operations per byte, 10-year retention at +85°C.
- Supervisor: TPS3828-33DBVR, nominal 1.6-s watchdog, -40°C to +85°C.
- Component temperature intersection: -40°C to +85°C. This is not a board-level qualification.
- Firmware timeouts: 20 ms page program and 600 ms sector erase. These are software timeout ceilings, not measured timings.
- Journal v3: six 192-byte slots (1,152 bytes / 14.06% of FRAM) store the map plus 16 saturating 32-bit erase-intent counters. Spare allocation excludes blocks at or above the W25Q16RV minimum 100,000 P/E-cycle threshold.
- The allocator uses those persisted counters on the physical backend; it commits each runtime erase intent before issuing NOR erase. A reset between commit and erase may conservatively over-count by one.
- Journal v2 is not in-place compatible with v1; existing media require factory re-provisioning. This is acceptable only for the unassembled prototype, not a deployed product upgrade.

### 7. Verification evidence
Report the latest non-cancelled CI workflow and its exact commit. Keep evidence classes separate:
- Host C tests.
- Python/model tests.
- Virtual SPI driver tests.
- ARM target build/static ELF analysis.
- KiCad ERC/DRC.
- Physical HIL and measurements (not completed).

Never merge these into a single claim such as “fully hardware tested”.

### 8. Innovation and differentiation
Defensible contribution:
- durable recovery state;
- source validation before destructive actions;
- persistent mapping reconstruction after reset;
- criticality-aware service degradation;
- explicit fail-closed policy;
- transparent failure evidence and testable invariants.

Do not claim new ECC, silicon repair, independent triplication or zero data loss.

### 9. Stakeholder and India deployment fit
- OEM: BOM, area, boot latency, write endurance, component sourcing, manufacturing test.
- Manufacturer: exact MPN, package, process, qualification, lot traceability and PCN lifecycle.
- Technician: diagnostic codes, local logs, replaceable module, recovery procedure.
- Consumer: data-loss transparency, repair cost, privacy and offline operation.
- India: local design/firmware/PCB assembly opportunity; disclose imported IC dependence; qualify brownout, heat, humidity, EMI/ESD and repair workflows for the actual application.

### 10. Feasibility gates and next milestone
- Current: software and CAD prototype evidence.
- Pending: rerun ARM target/factory builds and stack analysis after journal v3; complete exact device-profile sign-off, physical assembly, power/current measurements, SPI waveform, watchdog timing, physical power-cut HIL and runtime stack watermark.
- Next milestone: close the cold-boot/power-cut matrix and complete a controlled physical prototype bring-up.
- Product qualification and safety certification are outside current evidence.

## Figures and evidence to use

Prefer current B2-J artifacts and dated results:
- README architecture and transactional recovery figures.
- Current B2-J PCB and schematic, not Rev A/B2-I renders.
- Latest M3 results only with matching raw CSV and report.
- Latest CI workflow for code test totals.
- Current B2-J ERC/DRC reports.
- New regression test and source diff for the reclaimed-block ordering correction.

## Claims checklist before export

- [ ] Official organiser template used without changing required slide order.
- [ ] Every numerical claim has a source file, datasheet page or test artifact.
- [ ] Test totals match the latest successful CI run.
- [ ] Rev B2-J and exact MPNs used consistently.
- [ ] Simulation, virtual HIL, target build and physical HIL are labelled separately.
- [ ] Common-mode failure limits are stated.
- [ ] No automotive/medical/safety certification claim.
- [ ] No claim of zero data loss or universal memory repair.
- [ ] Physical tests are marked pending until evidence is captured.
