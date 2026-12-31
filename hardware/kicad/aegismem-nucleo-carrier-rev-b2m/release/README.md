# AegisMem B2-M NUCLEO-L432KC carrier

**Revision:** B2-M engineering candidate. This is a carrier for the separate NUCLEO-L432KC module. It adds the existing NOR/R0 FRAM path plus expansion headers for the two additional physical FRAM devices on the B2-M redundancy mezzanine.

## CAD and release files

- KiCad project: aegismem-nucleo-carrier.kicad_pro
- Native PCB: aegismem-nucleo-carrier.kicad_pcb
- Native schematic: aegismem-nucleo-carrier.kicad_sch
- Electrical netlist: main-netlist.xml
- Manufacturing package: release/
- Pin-map verifier: verify_carrier_pin_map.py
- Mezzanine interface: ../aegismem-b2m-redundancy-mezzanine/README.md

## Bus architecture

| Domain | Device | Bus | MCU pins | Chip select / address |
|---|---|---|---|---|
| R0 | U3 MB85RS64T | SPI3 | PB3/PB4/PB5 | PB0 / FRAM_CS_MCU |
| R1 | Mezzanine U1 MB85RS64T | SPI1 | PA5/PA6/PA7 | PA8 / FRAM1_CS_MCU |
| R2 | Mezzanine U2 MB85RC64TA | I2C1 | PB6/PB7 | 7-bit address 0x50 |
| NOR | U2 W25Q16RVCNJM | SPI1 | PA5/PA6/PA7 | PA4 / NOR_CS_MCU |

SPI1 and SPI3 start at 2 MHz. I2C1 starts at 100 kHz. NOR and R1 share SPI1 data/clock but have independent chip selects. The firmware serializes access to that bus.

## Expansion headers

**J7 ? I2C1 and R1 chip select**

| Pin | Silkscreen | Net |
|---:|---|---|
| 1 | 3V3 | +3V3 |
| 2 | GND | GND |
| 3 | I2C1 SCL | I2C1_SCL |
| 4 | I2C1 SDA | I2C1_SDA |
| 5 | FRAM1 CS# | FRAM1_CS_MCU |

**J8 ? SPI1**

| Pin | Silkscreen | Net |
|---:|---|---|
| 1 | SCK | SPI1_SCK |
| 2 | GND | GND |
| 3 | MISO | SPI1_MISO |
| 4 | MOSI | SPI1_MOSI |

The daughterboard's bottom-side female sockets J2 and J1 mate with J7 and J8 respectively. The connector pad maps are checked against the native PCB files.

## NUCLEO assembly requirements

Fit the NUCLEO-L432KC face-up with USB pointing right: carrier J1 mates with CN3 and J2 mates with CN4. For B2-M, **SB15, SB16 and SB18 must be OPEN**:

- SB15 isolates PB3/SPI3 SCK from the LD3 user-LED load. SWO is unavailable while PB3 is used for SPI3; SWD remains available.
- SB16/SB18 isolate PB6/PB7 I2C1 from PA6/PA5 A4/A5 nets now used by SPI1.

Do not apply 5 V to the 3.3 V carrier or mezzanine. J7/J8 are internal board-to-board interfaces, not field-cable connectors.

## Mechanical interface

Carrier extension holes H5/H6 at (66,4) and (66,44) align with mezzanine holes H1/H2 at (16,2) and (16,42) using translation (+50,+2) mm. The intended assembly uses M2.5 screws and nominal 8 mm spacers. The CAD coordinate check passes; actual connector engagement, spacer height and component clearance still require physical fit validation.

## Validation

Current local KiCad results: schematic ERC 0 violations; carrier PCB DRC 0 violations and 0 unconnected items. The autorouter completed with 0 unrouted nets. These are CAD checks, not assembled-hardware test results.

The B2-M revision is not approved for fabrication until the physical validation plan is completed and the release manifest is regenerated from the final sources.
