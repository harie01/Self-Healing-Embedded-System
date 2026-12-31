# AegisMem - Rev B2-J Carrier

**Product:** AegisMem. **Engineering revision:** B2-J. This is a carrier for a separate NUCLEO-L432KC module; the MCU and ST-LINK remain on that module.

## Current PCB views

| Top side | Bottom side |
|---|---|
| ![B2-J top side](renders/aegismem-b2j-top.png) | ![B2-J bottom side](renders/aegismem-b2j-bottom.png) |

**Electrical schematic:** [KiCad SVG](renders/schematic/aegismem-nucleo-carrier.svg) | [PDF](release/schematic.pdf) | [Board-layer PDF](release/board-layers.pdf)

**Layer views:** [Front copper](renders/layers/aegismem-nucleo-carrier-F_Cu.svg) | [Back copper](renders/layers/aegismem-nucleo-carrier-B_Cu.svg) | [Front silkscreen](renders/layers/aegismem-nucleo-carrier-F_Silkscreen.svg) | [Back silkscreen](renders/layers/aegismem-nucleo-carrier-B_Silkscreen.svg)

The front silkscreen carries the AEGISMEM product identifier and functional warnings/labels. The back silkscreen carries a mirrored AEGISMEM identifier and the `REV B2-J | NUCLEO-L432KC CARRIER` legend. Both sides are generated from the authoritative PCB source.

## Board summary

| Attribute | Value |
|---|---|
| PCB | 2 copper layers; 62.1 x 48.1 mm CAD extents |
| Footprints | 31 |
| Mounting | 4 x 2.7 mm NPTH holes for M2.5 hardware |
| Minimum routed track width | 0.15 mm |
| Default clearance | 0.20 mm |
| MCU interface | 3.3 V NUCLEO-L432KC headers; no 5 V tolerance claim |
| SPI | Shared SCK/MOSI/MISO, separate NOR and FRAM chip-selects; 2 MHz firmware profile |

## Main devices

| Ref | Device | Function |
|---|---|---|
| U1 | TI TPS3828-33DBVR | Supply supervisor, reset and watchdog |
| U2 | Winbond W25Q16RVCNJM | 16-Mbit (2-MiB) SPI NOR data store |
| U3 | RAMXEED MB85RS64TPNF-G-AME2 | 64-Kbit (8-KiB) SPI FRAM recovery journal |
| J1/J2 | 1x15 female socket strips | Mate with NUCLEO CN3/CN4 |
| J7 | 1x5 header | Lab/bench GPIO expansion; no external ESD array |
| C1-C3 | 100 nF ceramic bypass | Local device decoupling; C1 moved adjacent to U1 VDD in B2-J |

NOR and FRAM share SPI clock/data lines but have independent chip-selects. The three logical FRAM journal copies are on one physical FRAM die and therefore are not independent physical failure domains.

## NUCLEO connector map

| Function | MCU | NUCLEO connector |
|---|---|---|
| SPI SCK | PB3 / D13 | CN4-15 |
| SPI MISO | PB4 / D12 | CN3-15 |
| SPI MOSI | PB5 / D11 | CN3-14 |
| NOR CS# | PA4 | CN4-9 |
| FRAM CS# | PB0 | CN3-6 |
| WDI | PB1 | CN3-9 |
| Spare GPIO | PB6 / PB7 | CN3-8 / CN3-7 |
| Auxiliary CS# | PA8 | CN3-12 |
| +3V3 | - | CN4-14 |
| GND | - | CN3-4 / CN4-2 |
| NRST | - | CN3-3 / CN4-3 |

**Mating orientation (mandatory):** Fit the NUCLEO-L432KC face-up on top of the carrier with its USB connector pointing to the **right**. In this clockwise-rotated orientation, CN3 is the upper row and CN4 is the lower row; J1 mates with CN3 and J2 mates with CN4. Do not mount USB-left: that orientation reverses the rows and misaligns power and signal pins. A 1:1 paper overlay and physical sample-fit check are still required before fabrication.

**SPI assembly note:** SPI1 is now routed on PB3/PB4/PB5 (D13/D12/D11). The legacy PA5/PA6/PA7 connector pads J2.8/J2.7/J2.6 are disconnected from the SPI nets, so SB16/SB18 may remain in their factory state; no bridge surgery is required for SPI. PB3/D13 shares the LD3 user LED through SB15. Check the 2 MHz SCK rise/fall time on the assembled NUCLEO. If the LED load degrades the edge, open SB15 and repeat the measurement. Do not apply 5 V.

### J7 expansion header pin order

| J7 pin | Front silkscreen | Net / function |
|---:|---|---|
| 1 | 3V3 | +3V3 |
| 2 | GND | Ground |
| 3 | PB6 | Spare MCU GPIO |
| 4 | PB7 | Spare MCU GPIO |
| 5 | CS_AUX# | PA8 auxiliary active-low chip select |

These labels are printed beside the J7 pads on the front silkscreen. J7 has no external ESD protection and is for controlled lab/bench use only.

## Revision delta from B2-I

- Moved C1 adjacent to U1 VDD: pad-centre spacing reduced from approximately 5.95 mm to 1.552 mm.
- Routed C1 VDD directly on F.Cu and returned GND through a local via to the B.Cu plane.
- Relocated the TPS3828 front silkscreen label.
- Added a mirrored product/revision legend to B.SilkS in B2-J.
- Moved NUCLEO SPI1 routing from PA5/PA6/PA7 to PB3/PB4/PB5 and updated connector pads J1.14/J1.15/J2.15; the old PA pads are disconnected.

## CAD and release checks

**Physical test procedure:** [Rev B2-J validation gates](../../../docs/hardware/physical-validation-plan-rev-b2j.md).

The current native sources and release exports are generated with KiCad 10.0.6. The expected CAD gate is:

- ERC: 0 errors, 0 warnings.
- DRC: 0 violations, 0 unconnected pads and 0 footprint errors.
- Schematic/PCB parity: 0 issues.
- NUCLEO connector mapping: 16/16 assignments checked against ST UM1956 Rev 6; J7 expansion mapping: 5/5 pad nets checked against the documented pin order.
- STEP assembly: connector model origins checked against PCB top-surface placement.
- Release manifest: every listed file checked for exact size and SHA-256; no unlisted files.

Run `powershell -ExecutionPolicy Bypass -File export_rev_b2j.ps1` from the repository root to regenerate the candidate manufacturing package. Run `python verify_release_manifest.py` to verify its file set and checksums. The top/bottom 3D renders and schematic SVG are in `renders/` and are regenerated from the KiCad native sources.

**Headless CI library setup:** KiCad 10 validation installs the official `kicad-symbols`, `kicad-footprints` and `kicad-templates` packages, then copies the standard `sym-lib-table` and `fp-lib-table` into `$HOME/.config/kicad/10.0/` before ERC/DRC. The checks remain strict: unresolved library links are not suppressed or counted as a clean electrical pass.

## Physical and manufacturing boundary

**Not physically validated.** No assembled target was available. Connector fit, solderability, actual power/current, rail transients, SPI signal integrity, watchdog/reset timing, brownout recovery, runtime stack watermark and fault-injection behaviour on the populated board remain untested.

The `release/DO_NOT_FABRICATE_WITHOUT_SIGNOFF.txt` gate is intentional. Before fabrication, independently review Gerbers/drills, stack-up, copper weight, annular rings, mask and silkscreen clearances, component MPNs/availability, footprint dimensions, mounting holes, connector mating and assembly orientation. J7 is an unprotected lab header and must not be used as an exposed field-cable interface.
