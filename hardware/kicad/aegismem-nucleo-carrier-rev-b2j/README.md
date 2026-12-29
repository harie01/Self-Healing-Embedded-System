# AegisMem

NUCLEO-L432KC carrier hardware · current engineering revision: B2-J

## Product identity and revision status

The product name is **AegisMem**. `B2-J` is an engineering revision identifier only; it is not part of the product name. The board silkscreen and KiCad title block use AegisMem, while revision metadata remains B2-J for traceability.

J1/J2 are 1×15 female sockets for the separate NUCLEO-L432KC module. The carrier-only STEP assembly intentionally shows these mating sockets without the NUCLEO module. The exact NUCLEO-L432KC module model is not supplied by this repository; do not substitute an approximate board model and claim it is exact.

## Revision status

Rev B2-J is a controlled layout improvement derived from the verified Rev B2-I design. Rev B2-I is preserved unchanged in its own directory.

The Rev B2-J supervisor bypass capacitor C1 (100 nF, X7R, 0603) is now placed adjacent to U1's VDD pin. Its VDD connection is a short direct F.Cu segment; its GND return uses a local through-via into the existing B.Cu GND plane. The U1.5-to-C1.1 pad-centre distance is 1.552 mm, reduced from approximately 5.95 mm in Rev B2-I. The TPS3828 silkscreen label was relocated to eliminate text collisions.

## CAD verification

KiCad 10 CLI verification for the Rev B2-J native files:

- ERC: 0 errors, 0 warnings.
- DRC: 0 violations, 0 unconnected pads, 0 footprint errors.
- Schematic/PCB parity: 0 issues.
- No DRC exclusions are required for the reported checks.

These are CAD checks only. They do not prove electrical performance or manufacturability in a physical assembly.

## Authoritative files

- `aegismem-nucleo-carrier.kicad_pro` — KiCad project.
- `aegismem-nucleo-carrier.kicad_sch` — Rev B2-J schematic (same electrical design as B2-I; revision/title block updated).
- `aegismem-nucleo-carrier.kicad_pcb` — authoritative routed 2-layer Rev B2-J PCB.
- `AegisMem.kicad_sym`, `sym-lib-table` — project-local symbol library.
- `AegisMem_Mechanical.pretty/` — project mechanical footprint library.
- `bom.csv` — component list.
- `verify_carrier_pin_map.py` — NUCLEO connector-pad mapping check.
- `verify_release_manifest.py` ? validates release file coverage, byte sizes and SHA-256 hashes.
- `apply_rev_b2j.py` — reproducible, idempotent C1 placement correction for a B2-I source copy.
- `rev-b2j-erc.rpt`, `rev-b2j-drc.rpt` — current verification reports.
- `release/` — manufacturing and review exports.

## Electrical and mechanical summary

- 2 copper layers; 62.1 × 48.1 mm; 31 footprints.
- Minimum trace width: 0.15 mm; default clearance: 0.20 mm.
- NOR and FRAM share SPI signals with separate chip-selects.
- U1: TPS3828-33DBVR supervisor/watchdog.
- U2: W25Q16RVCNJM 16-Mbit SPI NOR, 2.7–3.6 V.
- U3: MB85RS64TPNF-G-AME2 64-Kbit SPI FeRAM, 1.8–3.6 V.
- Board I/O is designed for the 3.3 V NUCLEO-L432KC interface. **Do not apply 5 V.**

## Decoupling and watchdog design notes

- C1: 100 nF X7R 0603, now local to U1 VDD.
- C2/C3: 100 nF X7R 0402 local bypass capacitors for U2/U3; retained.
- R2 remains 1 kΩ as the TPS3828 WDI pull-down. Do not increase it to 10–47 kΩ without rechecking the WDI input-current and low-level threshold worst case. A nominal 3.3 V rail and 190 µA input-current bound imply about 0.19 V across 1 kΩ, versus 1.9 V across 10 kΩ.
- J7 is a general-purpose expansion header. It is not a field-cable-rated interface and has no added external ESD array in this revision.

## NUCLEO connector mapping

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

**Assembly constraint:** SB16 and SB18 must be OFF for this SPI routing configuration. Confirm the exact NUCLEO board revision, connector orientation and solder-bridge state before fitting.

## Physical validation boundary

No physical target hardware is currently available. Therefore the following remain NOT TESTED: board assembly, connector fit, solderability, power-up/current draw, rail transient response, SPI signal integrity/timing, watchdog reset timing, brownout recovery, fault-injection behaviour on the assembled board, and runtime stack watermark measurement.

Before fabrication, have the Gerbers, drill files, component placement, BOM/orderable suffixes, footprint dimensions, connector mating and mounting-hole clearances independently reviewed. After assembly, execute the project's physical validation plan. Do not describe Rev B2-J as hardware-validated until those tests are performed.

## Revision delta

| Item | Rev B2-I | Rev B2-J |
|---|---|---|
| C1-to-U1 VDD pad-centre distance | ~5.95 mm | 1.552 mm |
| C1 GND return | Existing remote GND via | Local GND via to B.Cu plane |
| TPS3828 silkscreen | Overlaps C1 region | Relocated; DRC clean |
| Electrical netlist | Baseline | Unchanged |
| PCB DRC | 0 violations | 0 violations |
| Physical validation | Not performed | Not performed |


## Manufacturing release

`export_rev_b2j.ps1` reproduces the KiCad CLI release exports in `release/`. The package includes Gerbers, separate plated/non-plated Excellon drills, placement CSVs, schematic PDF/BOM/netlist, IPC-D-356 test netlist, STEP assembly, board-layer PDF, and final ERC/DRC reports.

**Fabrication gate:** `release/DO_NOT_FABRICATE_WITHOUT_SIGNOFF.txt` is intentional. The files are candidate manufacturing data only; independent DFM review and physical validation are still required.
