# AegisMem release-readiness record

**Release state: engineering prototype. Not fabrication-approved, not physically assembled, and not physically validated.**

This record is aligned to the Rev B2-J carrier and journal-v3 firmware. Earlier Rev A / Rev B2-I documents and results are historical only; they must not be used as current BOM, timing or test evidence without an explicit revision match.

## Latest observed evidence

| Area | Evidence | Boundary |
|---|---|---|
| C99 recovery engine | 34/34 strict host tests; 34/34 ASan/UBSan in CI run #139 | Host execution and sanitizer evidence |
| Python model and simulator | 51 tests, 1 skipped in CI run #139 | Software model only; local Windows run showed 5 skips, so environment skip variance remains |
| NOR geometry and power-cut model | 4/4 local tests | Model, not a real flash chip |
| Firmware driver integration | 7/7 default profile; 8/8 NUCLEO profile in local run | Host-mocked SPI/GPIO/UART |
| Virtual SPI HIL | 29 checks passed locally | Actual driver/adapter against stateful software models; not physical HIL |
| STM32L432KC target | CI cross-build passed with GNU Arm Embedded GCC 14.2.1 | ELF/linker checks, not execution on an MCU |
| Target RAM / stack | engine 304 B; fault map 176 B; stack path 3,660 B against 8,192 B reservation | Static analysis; runtime watermark remains open |
| Rev B2-J CAD | Earlier recorded ERC/DRC: 0 violations; connector map 16/16 | Historical CAD evidence; rerun after design changes |
| Release manifest | 27 files and SHA-256 hashes matched in local run | File-integrity check only |
| Pin-map checker | Partial result now classified as SKIP by runner if netlist validation is unavailable | Full net-to-pad validation remains open |

Latest completed CI evidence: [run #139](https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52441490851). Both validation and target-build jobs passed; the corrected runner reports 12 passed, 0 failed and 1 skipped (full H-03 net-to-pad validation unavailable).

## Five-stage readiness

| Stage | Status | Acceptance condition |
|---|---|---|
| 1. Architecture and component review | Substantially complete for prototype | Rev B2-J and selected part profiles documented; final supplier/lot verification remains open |
| 2. Software, simulation and target build | Passed with evidence boundaries | CI and local tests pass; current branch CI after the partial-check correction must be green |
| 3. PCB assembly and electrical bring-up | Not started | Assemble and inspect the carrier; current-limited power-up; measure rails, reset and SPI |
| 4. Physical fault injection and recovery | Not started | Instrumented power-cut, real NOR/FRAM operation, watchdog and cold-boot recovery |
| 5. Reliability and product qualification | Not started | Endurance, environment, EMC/ESD, sourcing/lifecycle, manufacturing and field validation |

## Feasibility checklist

| Claim / requirement | Current evidence | Honest status |
|---|---|---|
| Commercial components and implementable architecture | STM32L432KC + W25Q16RV + MB85RS64T + TPS3828-33 profiles and CAD | Design feasibility supported; procurement/lot qualification open |
| ≤2 W power | Datasheet-based architecture estimate only | **Not verified**; no measured current or power |
| Fault classification and recovery policy | Implemented: corrected SECDED + matching CRC → durable SUSPECT; permanent integrity failures → DEAD; backup-verified relocation and cold-boot resume | 36/36 C99 core tests passed locally; physical diagnostic coverage remains unestablished |
| Fault isolation | Persistent logical quarantine and fault-map journal | Host/virtual evidence |
| Relocation | Spare validation, page-aware NOR writes, readback verification and mapping commit | Host/virtual evidence; physical operation not tested |
| Safe degraded mode | Optional-task shedding and critical-task fail-closed policy | C regression evidence; target/physical behaviour unverified |
| Power-loss safety | Journal-v3 intent protocol plus a new SUSPECT scrub interruption/resume regression | Model evidence only; real supply-collapse behaviour unverified |
| Watchdog supervision | TPS3828 driver and health-cycle policy; one-candidate-per-cycle regression | Host/target-build evidence; timing margin not measured |
| Memory/resource fit | Target structure budgets and static ELF/stack checks | Static cross-build evidence; runtime stack watermark open |
| Manufacturing feasibility | Rev B2-J KiCad sources, BOM, Gerber/STEP release package, historical ERC/DRC | Design artifacts exist; independent DFM and physical assembly review open |
| India deployment relevance | Local design, PCB assembly, test, repair and service are plausible value-chain activities | No domestic silicon-manufacturing claim; supplier and certification work remains |

## Non-negotiable release blockers

1. Verify exact orderable MPN, package, date/lot code and supplier traceability for every fitted part.
2. Confirm W25Q16RV JEDEC ID and MB85RS64T RDID on real devices; host profiles are not a substitute.
3. Confirm the TPS3828 WDI pull-down, open-drain RESET pull-up and NRST wiring against the actual carrier and NUCLEO revision.
4. Perform current-limited power-up and measure 3.3-V rail, reset behaviour and supply current.
5. Capture SPI transactions and timing on real NOR/FRAM devices.
6. Measure the complete worst-case successful health-cycle time against the minimum watchdog timeout from the exact TI datasheet revision; nominal 1.6 s alone is not an acceptance limit.
7. Perform instrumented power cuts during FRAM journal writes and NOR program/erase, then cold boot and verify journal quorum, mapping and data.
8. Measure runtime stack high-water mark and representative interrupt nesting on the MCU.
9. Complete independent Rev B2-J DFM, connector mating, solderability, ESD/EMI and assembly review.
10. Archive raw instrument traces, firmware hash, board revision/serial, component markings and test conditions.

## No-go claims

Do not claim:
- physical self-healing or silicon-level repair;
- measured ≤2 W power;
- real power-fail immunity or physical watchdog timing;
- field endurance, lifetime or reliability percentages;
- independent TMR failure domains (all journal replicas share one FRAM die);
- executable Golden Core recovery or independent boot authority;
- automotive, medical, aviation, railway or other safety-critical qualification;
- production or manufacturing readiness.

## Evidence labels

- **Implemented:** source or design exists.
- **Host-tested:** desktop execution passed.
- **Simulated:** deterministic software model/fault campaign.
- **Virtual HIL:** actual driver/adapter with software peripheral models.
- **Target-built:** cross-compiled and statically inspected for named MCU.
- **CAD-checked:** KiCad/ERC/DRC/netlist or manifest checks.
- **Physically measured:** instrumented assembled hardware result.

A stage is complete only when its stated acceptance evidence exists. Lack of hardware does not convert a physical gate into a pass.
