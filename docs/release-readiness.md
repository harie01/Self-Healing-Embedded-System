# AegisMem release-readiness record

**Release state: engineering prototype ? not fabrication-approved and not physically validated.**

## Evidence currently available

| Area | Evidence | Boundary |
|---|---|---|
| C99 recovery engine | Strict host build and C tests | Host execution only |
| Python reference model | Unit tests and differential tests | Simulated model only |
| Physical NOR geometry model | Page/sector/bit-transition and power-cut tests | Model, not a real flash chip |
| STM32L432 target | ARM ELF and map generated with xPack GCC 15.2.1 | Cross-build is not target execution |
| Firmware driver integration | Host mocks for SPI, FRAM, watchdog and UART | No real peripheral signals measured |
| ELF layout | check_elf.py and linker assertions | Static image inspection |
| Stack | GCC .su static frame analysis; 8-KiB MSP reservation | Runtime stack watermark still required |
| KiCad Rev A | Saved ERC/DRC reports show zero findings under configured rules | Several checks excluded; no fabrication approval |
| HIL harness | Mock self-test | No physical HIL run |

## Latest local verification run

- Combined host, integration, HIL-mock and KiCad ERC/DRC suite: **11/11 passed**.
- Runtime and one-time factory ARM images: linked and passed the ELF/stack checker.
- Target ABI size probe: engine context 240 B, fault map 112 B.
- Runtime ELF: .text 11,472 B, .golden_core 80 B, .data 0 B, .bss 8 B, 8-KiB MSP reservation.
- Reviewed static stack path: 3,524 B, leaving 4,668 B of the reserved stack by static analysis.

These results are software, target-build and CAD static evidence only. They do not change the physical-validation status.

## Release blockers

1. Confirm exact orderable manufacturer part numbers and package suffixes for every fitted component.
2. Confirm the PCB fabricator accepts 0.12-mm track width, 0.20-mm clearance, via sizes and the four-layer stack-up.
3. Resolve or explicitly waive all KiCad exclusions, especially footprint courtyard and footprint-filter checks.
4. Review power entry, current-shunt dissipation, watchdog timing limits and memory write protection.
5. Build and flash the factory image, then the runtime image, on the assembled Rev A board.
6. Measure supply current, rails, reset, UART, SPI timing, WDI behavior and stack high-water mark.
7. Run physical fault tests: NOR CS isolation, FRAM CS isolation, controlled data corruption, interrupted page program, interrupted sector erase and cold boot.
8. Archive raw instrument traces, firmware hashes, board serial/revision and test conditions.

## No-go claims

Do not claim universal development-board compatibility, physical self-healing, measured power below 2 W, silicon recovery latency, endurance lifetime, executable Golden Core recovery, or manufacturing readiness until corresponding evidence exists.

## Evidence labels

Use exactly these labels in reports and slides:

- **Static analysis** ? source, linker, ELF, memory-layout and stack-frame inspection.
- **Host test** ? compiled code executed on a desktop CPU, often with mocks.
- **Simulation** ? model-generated outcomes and synthetic fault schedules.
- **Target build** ? cross-compiled MCU image; not executed on the MCU.
- **Physical measurement** ? instrumented result from the assembled board, with raw evidence retained.

## Repository release hygiene

Keep source, editable KiCad project, design constraints, test source, raw benchmark inputs and selected plots. Ignore compiler build trees, object files, .su files, IDE state, Python caches, generated manufacturing outputs pending approval, temporary routing files and backup copies. Never delete a potentially valuable design artifact merely to make the tree look clean; exclude it from version control or archive it with provenance.
