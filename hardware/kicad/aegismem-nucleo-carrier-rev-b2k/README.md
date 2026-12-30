# AegisMem — Rev B2-K hardware candidate

**Engineering revision:** B2-K (work-in-progress candidate). **Base:** Rev B2-J. B2-J source remains preserved in its original directory. This is a carrier for a separate NUCLEO-L432KC module; the MCU and ST-LINK remain on that module.

> **Not a fabrication release.** B2-K currently implements the WDI debug-isolation circuit change. The bulk-capacitor/SPI-probe/MISO-bias, protected expansion-header and routing/assembly findings are still under review. Do not order this candidate.

## Board summary

| Attribute | Value |
|---|---|
| PCB | 2 copper layers; 62.1 x 48.1 mm baseline CAD extents |
| Footprints | 32 (B2-J base plus R11) |
| Mounting | 4 x 2.7 mm NPTH holes for M2.5 hardware |
| MCU interface | 3.3 V NUCLEO-L432KC headers; no 5 V tolerance claim |
| SPI | Shared SCK/MOSI/MISO, separate NOR and FRAM chip-selects; 2 MHz firmware profile |

## Revision delta from B2-J

- Added R11, a removable 0-ohm 0603 series link between MCU PB1 and TPS3828 WDI.
- Split the former WDI net into MCU_WDI and WDI_WD. J1.9 and R2.1 are on MCU_WDI; U1.4 and TP4 are on WDI_WD; R11.1/R11.2 bridge the two nets when R11 is populated.
- Changed R2 from 1 kOhm to 47 kOhm and retained it on the MCU side. With R11 removed, the TPS3828 WDI pin is disconnected and high-impedance; the MCU-side input remains weakly biased.
- Updated the schematic revision, PCB revision, and BOM for R11/R2.

## WDI debug-link assembly

**Normal operation:** populate R11 with the specified 0-ohm 0603 link. The MCU PB1 WDI signal reaches the TPS3828 WDI input.

**Debug isolation:** remove R11. The TPS3828 WDI input and TP4 are then isolated from MCU PB1. R2 remains on the MCU side as a 47 kOhm pull-down; it does not load the supervisor WDI pin when R11 is removed.

Do not remove R11 during normal watchdog operation. The TPS3828 may assert reset if WDI is left disconnected during ordinary operation, depending on the supervisor's timeout state.

## NUCLEO connector map

| Function | MCU | NUCLEO connector |
|---|---|---|
| SPI SCK | PB3 / D13 | CN4-15 |
| SPI MISO | PB4 / D12 | CN3-15 |
| SPI MOSI | PB5 / D11 | CN3-14 |
| NOR CS# | PA4 | CN4-9 |
| FRAM CS# | PB0 | CN3-6 |
| MCU watchdog heartbeat | PB1 | CN3-9 -> R11 -> TPS3828 WDI |
| Spare GPIO | PB6 / PB7 | CN3-8 / CN3-7 |
| Auxiliary CS# | PA8 | CN3-12 |
| +3V3 | - | CN4-14 |
| GND | - | CN3-4 / CN4-2 |
| NRST | - | CN3-3 / CN4-3 |

**Mating orientation:** NUCLEO-L432KC face-up on top of the carrier with USB connector pointing right. CN3 is the upper row; CN4 is the lower row. J1 mates with CN3 and J2 mates with CN4. A 1:1 paper overlay and physical sample-fit check remain required.

**SPI assembly note:** SPI1 uses PB3/PB4/PB5 (D13/D12/D11). Legacy PA5/PA6/PA7 carrier pads are disconnected. PB3/D13 shares the LD3 user LED through SB15; verify 2 MHz SCK edges on the assembled NUCLEO and open SB15 only if measured edge degradation requires it.

## Remaining hardware gates

| Finding | B2-K status |
|---|---|
| P2-12 — watchdog debug isolation | Schematic/PCB implement removable R11 0R link and 47 kOhm MCU-side R2; ERC 0, DRC 0, parity 0, pin-map check passes. Physical watchdog-input high-impedance verification remains. |
| P3-3 — bulk capacitance, SPI probe access, MISO bias | Not implemented yet. |
| P3-4 — J7 series/ESD protection and optional I2C pull-ups | Not implemented yet. J7 remains lab-only and unprotected. |
| P3-5 — long routes and assembly simplification | Not implemented yet. Requires a reviewed placement/routing revision and fresh DRC/DFM. |
| P0-5 — NUCLEO fit | 1:1 overlay and actual sample-fit required. |
| P0-3 / P1-10 / P1-11 — timing and watchdog margin | DWT instrumentation added to firmware; actual board measurements and WDI scope capture required. |

## Verification status

The schematic netlist export confirms the intended WDI split:
- MCU_WDI: J1.9, R2.1, R11.1.
- WDI_WD: R11.2, TP4.1, U1.4.

Current B2-K candidate evidence is stored in verification/: ERC 0 errors/warnings, DRC 0 violations, 0 unconnected pads, 0 footprint errors, schematic/PCB parity 0, connector/WDI pin-map verifier passes, and BOM CSV/MPN validation passes. No B2-K STEP assembly export or release manifest has been generated; no manufacturing package is published. Physical NUCLEO fit, WDI electrical behaviour, SPI margins and DFM remain unverified.

## Physical and manufacturing boundary

**Not physically validated.** No assembled B2-K target has been tested. Connector fit, solderability, actual power/current, rail transients, SPI signal integrity, watchdog/reset timing, brownout recovery, runtime stack watermark and fault-injection behaviour on the populated board remain untested.

Do not fabricate B2-K until P3-3, P3-4 and P3-5 are implemented, reviewed and pass DRC/ERC/DFM, and until connector fit and timing tests are signed off.
