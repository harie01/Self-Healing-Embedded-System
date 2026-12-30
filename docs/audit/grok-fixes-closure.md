# Grok 47-finding closure register ? challenge branch

**Audit baseline:** original Grok review preserved in docs/audit/grok-fixes-original.txt.
**Working-tree base:** challenge branch, pre-change commit a050dbd8142376046704d92c513e0c05ee9f4c3364947f8433152ce5cfb7f072.
**Assessment date:** 2026-12-30.

## Closure summary: 28 closed, 16 partial, 3 open (47 total)

**This is not a 100% closure.** Closed means the software/design change is present and named automated evidence passes. Partial means a material engineering, fairness, or physical-validation dependency remains. Open means the proposed hardware change has not been implemented in the current Rev B2-K candidate.

## Current verification evidence

- New innovation method: Temporal-Replica Corroboration (TRC) re-reads an integrity-failing active or backup block twice and requires exact raw codeword/CRC stability before media quarantine or backup repair. A changing sample returns RECOVERY_PENDING, records READ_INSTABILITY and does not alter the map, rewrite a backup or consume a spare. Regression covers active reads, backup verification, background scrub and cold boot.

- Final post-TRC integrated regression: 18/18 steps pass, 0 skipped; C core 54/54, E-02 layout 5/5, STM32 default-profile firmware 14/14, NUCLEO profile 15/15, UART lab profile 16/16, Python 83 tests (one historical M2 reproduction test skipped inside the suite), HIL mock, virtual SPI HIL 51/51, Rev B2-J ERC/DRC/pin map, and SPICE 17/17. Evidence: results/validation/innovation-trc-final.json. Host/simulation evidence only, not physical hardware.
- Python suite: 83 tests pass; one historical M2 reproduction test skipped because its archived DLL/CSV pair is not restored.
- ARM runtime and factory images rebuilt after TRC and pass ELF/stack checker with GNU Arm 15.2.1; soft-float, no heap, 8 KiB stack reservation, static worst-case chain 3,820 B, static margin 4,372 B.
- ARM factory image: separate cross-build and ELF/stack checker pass with the same static stack analysis.
- Rev B2-J KiCad ERC/DRC: prior 0-violation evidence retained. Separate Rev B2-K candidate checks: ERC 0, PCB DRC 0, unconnected 0, schematic parity 0; connector/WDI map verifier passes.
- Connector map: 16 NUCLEO assignments, PB3/PB4/PB5 SPI, legacy PA5/PA6/PA7 pads explicit no-connect; geometry/orientation check passes.
- STEP assembly structural check passes; mating fit is not validated.
- Rev B2-J release manifest: 48 files and hashes verified by the final runner. B2-K is a separate engineering candidate and does not yet have an export/release manifest.
- SPICE: 17/17 behavioural checks pass; not transistor-level or physical evidence.
- M3 current-source campaign: 2,700 paired trials, k=1..9, source/library/raw CSV hashes verified; simulation only.

## Finding-by-finding status

| ID | Finding | Status | Evidence / remaining work |
|---|---|---|---|
| P0-1 | The firmware expects the wrong NOR flash ID, so it rejects the chip on its own parts list. | **CLOSED** | Runtime driver and device profile select W25Q16RV-M JEDEC EF 70 15; EF 40 15 remains a separate non-M/Q profile. Driver, BOM profile, HIL mock and datasheet notes agree. |
| P0-2 | The floating-point unit (FPU) is never switched on, so the first FPU instruction crashes boot. | **CLOSED** | Target builds use -mfloat-abi=soft; checked ELF has no FPU architecture attribute or VFP instructions. Runtime and factory images pass the ELF checker. |
| P0-3 | Error-correction maths is so slow at 4 MHz that the watchdog should reset even a healthy node. | **PARTIAL** | ECC/CRC code and one-candidate-per-health-cycle policy are optimized. Firmware now enables DWT CYCCNT and reports max engine-step cycles plus max complete health-loop microseconds; host regression and ARM builds pass. Actual STM32 workload maxima and watchdog margin still require board measurements. |
| P0-4 | The watchdog is fed only every second loop. | **CLOSED** | Watchdog service emits a complete high-to-low WDI pulse only at permitted healthy/progress checkpoints; driver polling loops do not feed WDI. Host driver/HIL regressions pass. |
| P0-5 | The NUCLEO socket rows are mirrored for the way the CAD mounts them. | **PARTIAL** | Connector map and board geometry pass the KiCad-backed verifier: J1/CN3 upper, J2/CN4 lower, USB-right orientation, 16 signal assignments. A 1:1 print overlay and real NUCLEO sample-fit remain required before fabrication. |
| P0-6 | Factory provisioning can fail permanently, with no way to recover. | **CLOSED** | Destructive factory image resets all six FRAM journal slots to 0xFF, prepares/verifies spares and preserves valid wear metadata. Runtime image remains non-destructive. Factory ARM image/ELF checks pass; physical power-cut rerun is still required. |
| P1-1 | A fixable one-bit error crashes a critical task if its backup is damaged. | **CLOSED** | Corrected active SECDED data can serve as recovery source when backup is damaged, provided journal CRC matches; negative regression covers the path. |
| P1-2 | Every temporary one-bit glitch permanently uses up a spare block. | **CLOSED** | Transient corrected errors are counted per block and scrubbed in place until threshold; they are not immediately treated as permanent failures. M3 confirms thresholded relocation semantics. |
| P1-3 | One failed read marks a healthy block dead forever. | **CLOSED** | Transient bus/timeout errors are retried/returned without permanently quarantining a good block; dedicated tests cover active and spare transport failures. |
| P1-4 | Damage to the single golden block destroys all spares and stops the node. | **PARTIAL** | External Golden NOR sector is treated as a repairable reference cache and its failure no longer directly takes telemetry down in fail-closed mode. MCU .golden_core is only an 80-byte integrity anchor, not a full independent recovery bootloader; full recovery-domain redundancy remains incomplete. |
| P1-5 | Several failures end in an endless reset loop with no telemetry. | **CLOSED** | Boot/runtime failures enter a storage-independent diagnostic safe loop, retain reset/error state in NOLOAD memory, emit UART diagnostics and continue watchdog servicing. |
| P1-6 | One permanently bad FRAM slot eventually blocks all journal writes. | **CLOSED** | FRAM journal commits require a 2-of-3 replica quorum and can continue with one bad slot/replica while two replicas remain healthy; tests cover later commits and reboot. |
| P1-7 | No application can read or write the protected data. | **CLOSED** | Engine exposes bounded application record read/write APIs with versioned, journal-committed updates and tests. |
| P1-8 | There is no way to inject a block fault on real hardware. | **CLOSED** | Test-only UART lab profile provides bounded FAULT FLIP/BUS/TIMEOUT/CLEAR commands. Not enabled in production runtime image; actual board injection remains a physical test. |
| P1-9 | Damaged backups and the golden block go unnoticed while running. | **CLOSED** | Background scrubbing checks backup copies and Golden cache integrity and can rebuild damaged backup copies from verified active data; host regression covers the cases. |
| P1-10 | Boot and provisioning run with no watchdog service. | **PARTIAL** | Physical progress callback services WDI only after verified milestones, and STM32 internal IWDG is enabled. DWT now reports cumulative startup cycles and the watchdog minimum-window reference; actual WDI pulse timing and worst-case boot/provisioning still need scope/logic-analyser confirmation. |
| P1-11 | The timing model badly understates recovery time. | **PARTIAL** | Timing constants and target budget are revised. Firmware now reports maximum engine-step cycles and complete health-loop microseconds including the 250 ms WFI interval. Hardware workload measurements and logic-analyser correlation remain outstanding. |
| P1-12 | The legacy experiment script is broken, and CI accepts its output. | **CLOSED** | M3 runner drains RECOVERY_PENDING transactions, validates every scheduled injection and uses the application read API. CI verifies raw counts, source/library hashes and experiment arithmetic. |
| P2-1 | One flipped bit in the stored CRC field condemns good data. | **CLOSED** | CRC-field corruption no longer condemns payload data when independently computed payload CRC matches journal expected CRC; negative tests cover active and backup cases. |
| P2-2 | Boot saves the quarantine before checking the backup. | **CLOSED** | Boot recovery validates backup/recovery source before persisting quarantine state; tests cover power-cut and reboot ordering. |
| P2-3 | Losing both copies of a critical task is a hard crash, not fail-closed. | **CLOSED** | Loss of both verified copies produces sticky SYS_FAIL_CLOSED and keeps diagnostics/telemetry alive instead of SYS_CRASHED. |
| P2-4 | Backups of shed tasks are never reused. | **CLOSED** | Shed-task backup mappings are invalidated; reclaimed active media is not reused until shed decision is durably committed to journal quorum. |
| P2-5 | Golden safe mode is unreachable. | **CLOSED** | Unreachable Golden fallback/safe-mode enum values are reserved legacy values and rejected by map validation; no application data is mapped to Golden Core. |
| P2-6 | Telemetry is a repeating full status, with some fields that cannot work on target. | **PARTIAL** | The 20-byte CRC-protected packet now transmits immediately when status bytes change, suppresses sequence-only changes, and emits a one-second heartbeat; timestamped fault events remain. Lifetime/reset metrics are still incomplete and the compact counters remain truncated, so protocol-level metric completeness is not claimed. Host tests cover change detection and heartbeat timing. |
| P2-7 | CPU faults hang silently and there is no internal watchdog. | **CLOSED** | Fault handlers capture CFSR/HFSR/DFSR/AFSR/MMFAR/BFAR into retained NOLOAD state and reset; independent internal IWDG backend is configured. Runtime silicon fault injection remains outstanding. |
| P2-8 | The golden header check was optimised away. | **CLOSED** | Golden header validation uses volatile flash-resident loads; ELF checker verifies symbol/call chain so compiler cannot fold guard away. |
| P2-9 | All copies share one chip, one bus and one 64 KiB region. | **PARTIAL** | Logical blocks map to separate 64-KiB NOR regions and regression checks unique region assignment. All copies still share one NOR die, SPI bus, MCU and supply; not independent-die redundancy. |
| P2-10 | Drivers skip reset and protection checks. | **CLOSED** | NOR init issues 66h/99h software reset after BUSY-safe startup and verifies BP bits/WEL. FRAM init checks protection bits and every WREN verifies WEL before write. |
| P2-11 | The HIL runner rejects the selected FRAM and can pass without telemetry. | **CLOSED** | HIL mocks use selected FRAM RDID profile and runner requires valid telemetry frames; mock self-test and model-driven SPI-board HIL pass. |
| P2-12 | The external watchdog cannot be disabled for debugging. | **PARTIAL** | Rev B2-K adds a removable 0-ohm R11 series link between MCU_WDI and WDI_WD; R2 is changed to 47 kOhm and remains on the MCU side. KiCad ERC 0, DRC 0, unconnected 0, parity 0 and WDI pad-map checks pass. Physical verification that removing R11 leaves TPS3828 WDI high-impedance and does not compromise normal reset behaviour remains. |
| P2-13 | SPI uses pins that need solder-bridge surgery. | **CLOSED** | NUCLEO SPI1 moved to PB3/PB4/PB5 (D13/D12/D11). Legacy PA5/PA6/PA7 carrier pads are explicit no-connects; connector verifier and DRC pass. PB3 LD3/SB15 load still requires physical edge validation. |
| P2-14 | Benchmarks flatter the design. | **PARTIAL** | Current M3 campaign is source-locked and documents workload limits. It still lacks equal-storage N-copy+ECC baseline and random fault placement across all tasks, so benchmark superiority is not fully isolated. |
| P2-15 | Tests miss several safety checks. | **PARTIAL** | New negative tests cover physical layout, NUCLEO pins, fail-closed, transport errors, journal quorum, stack chains and HIL. Previous 25-mutant campaign has not been rerun to prove all missed mutations are now caught. |
| P2-16 | Re-provisioning forgets wear and leaves spares dirty. | **CLOSED** | Factory provisioning blanks journal slots, preserves valid wear metadata and erases/verifies spare sectors; implementation is in destructive factory-only image. Physical power-cut testing is still required. |
| P2-17 | Old documentation contradicts the code. | **PARTIAL** | Core architecture, prototype wiring, HIL procedure, timing, SPI and BOM docs were updated. Historical audit/archive documents still contain superseded statements and must remain clearly labelled historical. |
| P3-1 | Stale numbers in current docs. | **PARTIAL** | Current M3 and test counts are refreshed in new closure/benchmark reports, but all figures are not yet generated directly from CI and some historical result summaries retain different metric semantics. |
| P3-2 | Supervisor hysteresis is wrong in docs and SPICE. | **CLOSED** | TPS3828-33 hysteresis is corrected to 30 mV total; ngspice uses 15 mV half-band. SPICE suite passes 17/17. |
| P3-3 | No bulk capacitor, SPI test points or MISO pull resistor. | **OPEN** | Still absent from B2-K: 4.7-10 uF bulk capacitor, six-signal SPI probe header/test points and weak MISO pull-up. Do not fabricate until a reviewed hardware revision addresses this. |
| P3-4 | J7 has no protection, and CS_AUX has no SPI pins beside it. | **OPEN** | J7 remains a lab-only unprotected expansion header in B2-K; no series/ESD protection or optional I2C pull-ups have been added. Keep it disconnected from external field wiring. |
| P3-5 | Long detours and awkward assembly. | **OPEN** | Long CS/3V3 routes, dense placement and 0402 capacitors have not been reworked in B2-K. Requires layout revision and fresh DRC/DFM review. |
| P3-6 | The BOM is not orderable as written. | **CLOSED** | BOM now assigns manufacturer/MPN fields to active ICs, resistors, capacitors, LEDs and connectors; D1 green/D2 red are explicit. Physical mating/package-height confirmation remains required before purchase. |
| P3-7 | Default build targets the old Rev A board. | **CLOSED** | AEGIS_BOARD_NUCLEO_L432KC now defaults ON; Rev B2-J NUCLEO pin mapping is the default build profile. |
| P3-8 | Busy-waiting and unused features. | **PARTIAL** | Target delay path uses WFI, ADC1 VREFINT and temperature channels are implemented, and stack-watermark high-water/budget is reported. Runtime watermark measurement on hardware remains open. |
| P3-9 | Unfinished or orphaned modules. | **PARTIAL** | E-02 FRAM stride is corrected from 128 to current 192-byte journal wire size with a geometry regression. E-02 remains a separate reduced physical-layout model; F411 header is not a validated second target. |
| P3-10 | The Unicorn emulation script cannot be reused. | **CLOSED** | Unicorn runner accepts explicit ELF path, discovers symbols from ELF symbol table and no longer depends on a fixed D: path/address list. |
| P3-11 | CI gaps. | **PARTIAL** | CI now has runtime and factory ARM build/ELF verification, current-source M2/M3 campaigns and host/HIL regression. KiCad ERC/DRC is not yet a CI job, ARM compiler version is not pinned to local 15.2 release, and web dependency-lockfile/pinning review remains. |
| P3-12 | Minor documentation and drawing errors. | **PARTIAL** | B2-J README, connector map, BOM, HIL procedure, SPI pinout and M3 interpretation were corrected. Repository-wide historical-document/drawing audit is still needed; superseded Rev A/B2-I material must stay labelled. |

## Release decision

**Do not order/fabricate Rev B2-K yet.** Remaining open hardware design work: bulk capacitor/SPI test access/MISO bias (P3-3), J7 ESD/series/I2C protection (P3-4), and routing/assembly simplification (P3-5). P2-12 is only CAD-verified; P0-5, P0-3, P1-10/P1-11 and P3-8 still require physical fit/timing/stack measurements before hardware readiness can be claimed.

After the final BOM and metadata refresh, rerun the release-manifest verifier and all regression gates. Commit/push only after the report, source snapshots and manifest are mutually consistent.

## 2026-12-30 research addendum: M4 cross-task methodology

M4 is implemented in `experiments/run_m4_cross_task.py`, verified by `experiments/verify_m4_cross_task.py`, and included in `.github/workflows/challenge-model.yml`. The current 2,400-trial campaign passed provenance, schedule-pairing, architecture-coverage, complete-AegisMem-injection and summary-recomputation checks. Results and methodological limitations are documented in `docs/research/m4-cross-task-methodology.md`.

The 47-finding count remains **28 closed, 16 partial, 3 open**. P2-14 remains partial because equal-storage N-copy+ECC has not been implemented. P2-15 remains partial because the original 25-mutant set is not available for an auditable rerun. P3-1 and P3-11 remain partial because the full repository metric pipeline and KiCad/toolchain CI gates are not complete. No physical hardware gate is closed by M4.
