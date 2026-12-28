# AegisMem release-readiness record

**Release state: engineering prototype. Not fabrication-approved and not physically validated.**

## Evidence currently available

| Area | Evidence | Boundary |
|---|---|---|
| C99 recovery engine | Strict host build and 22 C tests | Host execution only |
| Python reference model | 46 unit tests | Simulated model only |
| Physical NOR geometry model | Page/sector/bit-transition and power-cut tests | Model, not a real flash chip |
| STM32L432 target | Four clean ARM runtime/factory builds across Rev A and Nucleo profiles | Cross-build is not target execution |
| Firmware driver integration | Rev A 6/6 and Nucleo 7/7 host-mock tests | No real peripheral signals measured |
| ELF layout and stack | Four ELF checks; no heap; 8 KiB stack reservation; 3,524 B static worst-case estimate | Static analysis only; runtime watermark still required |
| KiCad Rev A | ERC and DRC both report zero violations and zero unconnected items | Configured exclusions remain; not fabrication approval |
| HIL harness | Mock self-test passed | No physical HIL run |

## Latest local verification

- Full host, board-profile, HIL-mock and KiCad suite: **13/13 passed**.
- Four ARM images linked and passed ELF/stack checks:
  - Rev A runtime: .text 11,508 B.
  - Rev A factory: .text 11,392 B.
  - Nucleo runtime: .text 11,548 B.
  - Nucleo factory: .text 11,432 B.
- All four images: .golden_core 80 B, .data 0 B, .bss 8 B, 8 KiB MSP reservation.
- Static stack estimate: 3,524 B; 4,668 B remains within the reserved stack.
- The Nucleo target is configured for 4 MHz MSI and 1 MHz SPI1. The simulator timing profile was corrected to reflect these clocks and the 292-byte NOR record's two-page programming. Timing remains estimated, not measured.

These results are software, cross-build, static-analysis and CAD evidence. They do not establish physical operation or reliability.

## Five-stage status

| Stage | Status | Reason |
|---|---|---|
| 1. Design and architecture verification | In progress | Nucleo architecture and main component choices reviewed; exact NOR module MPN/schematic and final BOM sign-off remain open |
| 2. Firmware and simulation verification | In progress | Automated suite and four target builds pass; timing is still modeled, and residual firmware/watchdog risks need review |
| 3. Development-board assembly and electrical validation | Pending | No physical board/module assembly or instrumented electrical measurements recorded |
| 4. Physical fault injection and recovery testing | Pending | No real-device HIL or physical fault injection recorded |
| 5. Reliability testing and research evidence | Pending | No physical endurance, repeated power-cut, environmental or statistical reliability dataset |

## Release blockers

1. Freeze exact orderable manufacturer part numbers and package suffixes for all fitted parts. The W25Q16JV module is currently **not approved** until its exact IC marking, PCB revision, schematic, level-shifter/regulator contents and WP#/HOLD# biasing are verified.
2. Verify the MB85RS64T marking and RDID on the physical FRAM.
3. Verify TPS3828 reset pull-up, NRST rise time, supervisor watchdog timing, and worst-case healthy-cycle duration on the assembled Nucleo.
4. Build and flash the Nucleo factory image, then the runtime image, on a real NUCLEO-L432KC + NOR/FRAM/supervisor prototype.
5. Measure 3.3 V rail behavior, supply current, reset, UART, SPI timing, WDI behavior, and runtime stack high-water mark.
6. Run controlled physical fault tests: NOR CS isolation, FRAM CS isolation, data corruption, interrupted page program, interrupted sector erase, and cold boot.
7. Archive raw instrument traces, firmware hashes, board serial/revision, component markings, and test conditions.
8. If Rev A fabrication is reconsidered, resolve the KiCad MCP Pro JLCPCB-standard DFM failure: 0.12 mm nominal trace width is below the reported 0.127 mm profile minimum; manually review annular ring, copper-to-edge, silkscreen and all exclusions.

## No-go claims

Do not claim universal development-board compatibility, physical self-healing, measured power below 2 W, silicon recovery latency, endurance lifetime, executable Golden Core recovery, or manufacturing readiness until the corresponding evidence exists.

## Evidence labels

Use these labels consistently:
- **Static analysis** - source, linker, ELF, memory-layout and stack-frame inspection.
- **Host test** - compiled code executed on a desktop CPU, often with mocks.
- **Simulation** - model-generated outcomes and synthetic fault schedules.
- **Target build** - cross-compiled MCU image; not executed on the MCU.
- **Physical measurement** - instrumented result from an assembled board, with raw evidence retained.

## Repository release hygiene

Preserve source, editable KiCad project, design constraints, test source, raw benchmark inputs and selected plots. Keep build trees, object files, stack-usage files, IDE state, caches and temporary outputs out of version control. Do not delete potentially valuable design artifacts merely to make the tree look clean; exclude or archive them with provenance.
