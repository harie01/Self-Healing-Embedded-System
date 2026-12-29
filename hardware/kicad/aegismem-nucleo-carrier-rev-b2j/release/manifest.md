# AegisMem CAD release manifest

**Engineering revision:** B2-J

**Status:** Candidate manufacturing data; engineering review required before fabrication.
**Design:** AegisMem carrier for a separate NUCLEO-L432KC module, 2-layer, 62.1 × 48.1 mm.
**KiCad:** 10.0.6 CLI on Windows.
**Board source:** `aegismem-nucleo-carrier.kicad_pcb`.
**Schematic source:** `aegismem-nucleo-carrier.kicad_sch`.
**Export date:** 2026-12-29 from the current AegisMem-branded native sources.

## Verification evidence

- ERC: 0 errors, 0 warnings.
- DRC: 0 violations, 0 unconnected pads, 0 footprint errors.
- Schematic/PCB parity: 0 issues.
- NUCLEO-L432KC connector mapping: 16/16 assignments pass against ST UM1956 Rev 6; J7 expansion mapping: 5/5 pad nets pass against the documented pin order.
- Front and back silkscreen identity, mirrored back-side text, J7 pin labels and minimum text height are checked by the cross-platform release verifier.
- STEP assembly structure: PCB body and five connector footprints present; connector origins match the five PCB top-surface positions.
- Physical assembly, electrical bring-up, signal integrity, watchdog timing, brownout recovery and power measurements: NOT TESTED.

## Manufacturing outputs

- `gerbers/`: front/back copper, solder mask, paste, silkscreen, board outline, and KiCad Gerber job file generated from the current branded PCB source.
- `drill/`: Excellon plated and non-plated drill files, drill maps, and drill report.
- `placement-all.csv`: all component positions, both sides, mm.
- `placement-smd.csv`: SMD positions, both sides, mm.
- `schematic.pdf`: schematic print.
- `schematic-bom.csv`: schematic-derived BOM.
- `schematic.net`: schematic netlist.
- `board-test-netlist.d356`: IPC-D-356 electrical test netlist.
- `assembly.step`: carrier-only 3D assembly model; the separate NUCLEO-L432KC module is not included.
- `board-layers.pdf`: multipage board-layer plot generated from the current branded PCB source.
- `final-erc.rpt`, `final-drc.rpt`: release-time checks.
- `SHA256SUMS.csv`: SHA-256 checksums for release files (excluding the checksum file itself).

## Drill summary

- Plated holes: 60 total (21 × 0.300 mm; 39 × 1.000 mm).
- Non-plated holes: 4 × 2.700 mm mounting holes.

## Design delta from Rev B2-I

C1 was moved adjacent to U1 VDD. The VDD route is a short direct F.Cu connection; the GND return uses a local via into the B.Cu ground plane. U1.5-to-C1.1 pad-centre spacing is 1.552 mm, versus approximately 5.95 mm in B2-I. No electrical nets, component values, memory devices, connector pin assignments or watchdog resistor values were changed.

## Source/export synchronization

The PCB source uses `AEGISMEM` on F.SilkS and mirrored `AEGISMEM` plus `REV B2-J | NUCLEO-L432KC CARRIER` on B.SilkS; J7 pins 1-5 are individually labelled. The title block identifies `AegisMem`, revision `B2-J`. Gerbers, drill data, placement exports, STEP, board-layer PDF, top/bottom 3D renders, copper/silkscreen layer SVGs and schematic SVG are regenerated from the current native sources with KiCad 10.0.6. The release checksum manifest is generated from those outputs. The STEP assembly depicts the carrier only and does not include the mating NUCLEO module.

## Release boundary

This package is not a fabrication sign-off. Review all Gerber layers, drill data, placement coordinates, BOM manufacturer/orderable suffixes, 3D model fit, connector mating, mounting-hole clearances, copper-to-edge clearances, solder-mask openings and assembly orientation with an independent reviewer/manufacturer. J7 has no added external ESD protection and is not rated for exposed field cabling. No additional bulk capacitor was added in this revision. Do not treat CAD DRC/ERC as evidence of physical or electrical validation.
