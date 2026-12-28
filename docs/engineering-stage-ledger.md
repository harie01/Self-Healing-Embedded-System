# AegisMem — Engineering Stage Ledger (Rev B2-I)

**Snapshot:** 2026-12-28  
**Branch:** challenge  
**Expected HEAD:** bd2b4393c2cb5402609cff39f4bcc4c858cde7e722fd85ff5bf9aa8ebc00e403  
**Repository policy:** preserve existing work; no commit, push, reset, clean, deletion, deployment, or Actions trigger.

## Overall status

- **12 of 13 engineering stages complete.**
- **Stage 13 is partially complete:** native carrier schematic, routing and active KiCad verification are complete; physical inspection, HIL and runtime stack measurement remain open.
- The six requested closure tasks: **2 complete, 2 partial, 2 blocked by physical hardware availability.**

## Stage ledger

| # | Stage | Status | Evidence / limitation |
|---:|---|---|---|
| 1 | Architecture and requirements | PASS | system architecture and recovery flow documented |
| 2 | C99 recovery engine and fail-closed policy | PASS | 29/29 C-core tests; explicit fail-closed when critical spare capacity is exhausted |
| 3 | NOR/FRAM geometry and power-cut host model | PASS | 4/4 layout tests; host model, not physical power-cut evidence |
| 4 | Firmware drivers and physical-storage adapter | PASS (host) | driver mocks and end-to-end adapter tests |
| 5 | NUCLEO-L432KC device profile | PASS (configuration) | PA5/PA6/PA7 SPI; PA4 NOR CS; PB0 FRAM CS; PB1 WDI |
| 6 | A/B boot metadata policy | PASS (module only) | host tests and target compile coverage; not an executable bootloader |
| 7 | ARM Cortex-M4F target build | PASS | xPack GCC 15.2.1; 15/15 build steps |
| 8 | Static stack/ELF analysis | PASS (static only) | 8,192 B reserved; 3,524 B reviewed static worst-case path; 4,668 B static margin |
| 9 | M2 archived reproduction | PASS / preserved | archived 900- and 1,800-trial evidence and original DLL preserved |
| 10 | M3 sequential fault campaign | PASS (simulated) | 4,800 trials, 48 groups; zero summary/CSV mismatches, zero silent corruption, zero AegisMem Golden fallback |
| 11 | Automated regression | PASS | prior fresh host/KiCad aggregate: 13/13; 0 failures |
| 12 | Demo and presentation content | PASS (simulated/documentary) | browser demo explicitly labelled simulated host model; 12-slide content updated |
| 13 | Native carrier PCB + physical HIL | PARTIAL | native schematic, routed PCB and active KiCad checks pass; physical assembly/HIL and runtime stack watermark not run |

## Latest Rev B2-I CAD verification

- Native KiCad schematic: `hardware/kicad/aegismem-nucleo-carrier-rev-b2i/aegismem-nucleo-carrier.kicad_sch`.
- Routed PCB: `hardware/kicad/aegismem-nucleo-carrier-rev-b2i/aegismem-nucleo-carrier.kicad_pcb`.
- Board: 2 layers, 62 × 48 mm, 31 footprints.
- Design rules: 0.15 mm minimum trace width; 0.20 mm clearance.
- ERC: **0 errors, 0 warnings**.
- DRC with schematic parity: **0 DRC violations, 0 unconnected pads, 0 footprint errors, 0 schematic-parity issues**.
- KiCad still lists 4 ERC and 5 DRC rule categories as ignored by project defaults. No violations were reported in active checks; ignored categories are not claimed as tested.

## Six closure tasks

| Task | Status | Evidence / remaining work |
|---|---|---|
| 1. Capture native Rev B2 schematic | COMPLETE | native `.kicad_sch`, project-local memory symbols and project settings |
| 2. Route all remaining connections | COMPLETE | routed Rev B2-I PCB; 0 unconnected pads |
| 3. Zero DRC/ERC and resolve ignored checks | PARTIAL | active checks: 0 violations/errors/warnings and 0 parity issues; 9 check categories remain ignored by KiCad defaults and need engineering review |
| 4. Verify header orientation and BOM | PARTIAL | ST connector mapping and SB16/SB18 isolation requirement checked; exact part package/MPN checked; physical board orientation and received part markings not inspected |
| 5. Assemble and run SPI/reset/watchdog/power-cut/fault HIL | BLOCKED | requires the actual NUCLEO board, assembled carrier and components |
| 6. Measure runtime stack watermark | BLOCKED | static analysis exists; runtime measurement requires executing the firmware on the target under representative worst-case load |

## BOM correction

The Rev B2-I NOR selection is now **Winbond W25Q16RVCNJM**, the current W25Q16RV replacement family in 150-mil SOP-8. The earlier W25Q16JV family is subject to a manufacturer product-termination notice. The W25Q16RV JEDEC ID is EF 40 15, matching the firmware's current ID check. Procurement still needs supplier lead-time and exact-order-code confirmation; the listed lead time is long and Winbond does not commit longevity for this product.

## Release boundary

AegisMem now has a **CAD-verified, fully routed NUCLEO carrier design and software-verified recovery prototype**. It is **not physically validated, not production-qualified and not cleared for fabrication release** until ignored-check review, physical inspection, BOM procurement sign-off and HIL pass.
