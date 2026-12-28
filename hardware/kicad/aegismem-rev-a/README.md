# AegisMem Rev A KiCad project

Four-layer, 80 mm ? 60 mm prototype board for the AegisMem embedded memory recovery demonstrator.

## Open the editable design

Open aegismem-rev-a.kicad_pro in KiCad 10. The project source consists of:

- aegismem-rev-a.kicad_sch ? editable schematic.
- aegismem-rev-a.kicad_pcb ? editable four-layer PCB.
- bom.csv ? component list; unresolved orderable suffixes are called out in design-notes.md.
- pin-map.csv ? MCU pin and net mapping.
- fp-lib-table and sym-lib-table ? project library tables.
- build_rev_a.ps1 and the Python generator/router scripts ? reproducible project generation and checks.
- renders/ ? 3D board images, SVG previews and schematic PDF.

Read design-notes.md, docs/hardware/datasheet-verification.md and docs/hardware-bring-up-guide.md before ordering or powering the board.

## Layer stack

1. F.Cu ? components and signal routing.
2. In1.Cu ? GND plane.
3. In2.Cu ? +3V3 plane.
4. B.Cu ? signal routing.

The router is restricted to the outer copper layers. Inner planes are poured after routing.

## Rebuild and check

From this directory in PowerShell:

~~~powershell
$env:KICAD_BIN = "C:\Program Files\KiCad\10.0\bin"
powershell -ExecutionPolicy Bypass -File .\build_rev_a.ps1 -SkipRoute
~~~

Omit -SkipRoute only when intentionally regenerating the routing. The script runs pin-map, ERC and DRC checks and writes fresh reports under audit-current/. That directory is generated and excluded from version control.

## Current release state

Saved ERC/DRC reports show zero errors/warnings and zero DRC/unconnected findings under the current configured rules. Some rule exclusions remain, including footprint courtyard and footprint-filter checks. The fabricator has not confirmed the 0.12-mm track width and 0.20-mm clearance. No board has been fabricated, assembled or physically tested.

This is a design prototype, not a fabrication release.
