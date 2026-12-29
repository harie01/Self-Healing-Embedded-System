# AegisMem repository map

Navigation index for the challenge branch. The root README is the public overview; this page identifies the engineering evidence locations.

## Current hardware revision

**Rev B2-J NUCLEO carrier (current):** hardware/kicad/aegismem-nucleo-carrier-rev-b2j/

Keep these revision-coupled files together:
- KiCad project, schematic and PCB source
- BOM and connector/pin mapping
- Release Gerbers and Excellon drill files
- Component placement CSVs and schematic-derived BOM/netlist/PDF
- STEP assembly and board-layer PDF
- Release ERC and DRC reports plus SHA-256 manifest
- Local design README and generator/verification scripts

Rev A and Rev B2-I are historical iterations. Rev B2-I is retained as the unchanged baseline for the B2-J layout update. Do not mix revision-specific BOMs, images, exports or reports.

## Source of truth by subject

| Subject | Primary location |
|---|---|
| Recovery engine | c_core/ |
| MCU firmware and drivers | firmware/ |
| Current carrier CAD | hardware/kicad/aegismem-nucleo-carrier-rev-b2j/ |
| Current BOM | hardware/kicad/aegismem-nucleo-carrier-rev-b2j/bom.csv |
| Test orchestration | scripts/run_all_tests.py |
| C and Python tests | tests/, firmware/tests/ |
| Virtual SPI HIL | tools/hil/run_virtual_board_hil.py and tools/hil/virtual_board_hil.c |
| WebAssembly feasibility harness | simulation/wasm-feasibility/ |
| Challenge branch verification report | docs/audit/challenge-branch-audit-2026-12-29.md |
| Experiment drivers | experiments/ |
| Raw and processed campaign data | results/m2/, results/m3_sequential/, results/data/ |
| Plots | results/plots/ |
| ARM and stack artifacts | results/firmware/, results/stack-analysis/ |
| Architecture and engineering notes | docs/ |
| Presentation outline | docs/presentation/ |

## Evidence classification

- **Host-tested:** C/Python test results and host execution.
- **Software-modelled:** fault campaigns and virtual SPI device behaviour.
- **Statically analysed:** compiler stack-usage and call-graph output.
- **Cross-compiled:** ARM ELF and linker map.
- **CAD-checked:** KiCad ERC/DRC reports.
- **Not physically verified:** PCB assembly, electrical bring-up, physical HIL, real watchdog/brownout behaviour and runtime stack watermark.

Do not merge these categories into a generic hardware-tested claim.
