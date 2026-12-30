> **Superseded by Rev B2-J (2026-12-30):** This B2i document describes the earlier PA5/PA6/PA7 SPI routing and SB16/SB18-off assembly constraint. Do not use it for the current B2-J carrier. The current design routes SPI1 on PB3/PB4/PB5; see docs/nucleo-l432kc-prototype.md and hardware/kicad/aegismem-nucleo-carrier-rev-b2j/README.md.

# AegisMem NUCLEO-L432KC Carrier — Rev B2-I

## Current status

The native KiCad design is saved in this folder. The latest recorded KiCad 10.0.6 checks report **0 ERC errors, 0 ERC warnings, 0 DRC violations, 0 unconnected pads and 0 schematic/PCB parity issues**, with no ignored checks in the final DRC run. This is CAD evidence only; it is not a substitute for physical assembly and electrical validation.

## Open the design

Open `aegismem-nucleo-carrier.kicad_pro` in KiCad 10 or later. The project-local `AegisMem.kicad_sym` and `sym-lib-table` provide the custom memory symbols. Footprints are embedded in the PCB. Standard KiCad 3D model libraries are used for component visualization; the exported STEP assembly below contains the assembled geometry for independent viewing.

## Authoritative files

- `aegismem-nucleo-carrier.kicad_pro` — project settings.
- `aegismem-nucleo-carrier.kicad_sch` — schematic source.
- `aegismem-nucleo-carrier.kicad_pcb` — routed 2-layer, 62 × 48 mm PCB.
- `AegisMem.kicad_sym`, `sym-lib-table` — project-local symbol library.
- `bom.csv` — Rev B2-I bill of materials.
- `generate_carrier_pcb.py` — board generation source.
- `verify_carrier_pin_map.py` — connector/pad mapping verification.
- `aegismem-rev-b2i-top.png`, `aegismem-rev-b2i-bottom.png` — latest top and bottom 3D renders.
- `aegismem-rev-b2i-virtual-assembly.step` — full 3D virtual assembly export.
- `aegismem-rev-b2i-board-only.step` — board-only STEP export.
- `carrier-erc-rev-b2i-2026-12-28.rpt`, `carrier-drc-rev-b2i-2026-12-28.rpt` — canonical dated CAD reports.
- `aegismem-nucleo-carrier.dsn`, `aegismem-nucleo-carrier.ses` — autorouter exchange/session artifacts.

## Electrical and mechanical summary

- 2 copper layers; 62 × 48 mm; 31 footprints.
- Minimum trace width: 0.15 mm; clearance: 0.20 mm.
- NOR and FRAM share SPI signals with separate chip-selects.
- U1: TPS3828-33DBVR supervisor/watchdog.
- U2: W25Q16RVCNJM 16-Mbit SPI NOR, 2.7–3.6 V.
- U3: MB85RS64TPNF-G-AME2 64-Kbit SPI FeRAM, 1.8–3.6 V.
- Board I/O is designed for the 3.3 V NUCLEO-L432KC interface. **Do not apply 5 V.**

## Connector mapping

| Function | MCU | NUCLEO connector |
|---|---|---|
| SPI SCK | PA5 | CN4-8 |
| SPI MISO | PA6 | CN4-7 |
| SPI MOSI | PA7 | CN4-6 |
| NOR CS# | PA4 | CN4-9 |
| FRAM CS# | PB0 | CN3-6 |
| WDI | PB1 | CN3-9 |
| Spare I²C/GPIO | PB6 / PB7 | CN3-8 / CN3-7 |
| Auxiliary CS# | PA8 | CN3-12 |
| +3V3 | — | CN4-14 |
| GND | — | CN3-4 / CN4-2 |
| NRST | — | CN3-3 / CN4-3 |

**Assembly constraint:** SB16 and SB18 must be OFF for this SPI routing configuration. Confirm the exact NUCLEO board revision, connector orientation and solder-bridge state on the physical board before fitting.

## Firmware and validation boundary

The companion firmware includes NOR/FRAM drivers, watchdog policy, diagnostics and stack-watermark instrumentation. The firmware cross-build and host/virtual tests do not prove physical SPI timing, reset behaviour, power integrity, watchdog timing or runtime stack use. Those remain physical validation gates.

Before fabrication or connection, verify received component markings and exact orderable suffixes, inspect physical connector mating, and execute `docs/hardware/physical-validation-plan-rev-b2i.md` after assembly.