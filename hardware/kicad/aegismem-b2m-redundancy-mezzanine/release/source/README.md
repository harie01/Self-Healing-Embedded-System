# AegisMem B2-M three-FRAM redundancy mezzanine

This sidecar board adds the second SPI FRAM (R1) and the I2C FRAM (R2) to the B2-M carrier. It is a separate 2-layer PCB with bottom-side female sockets, top-side FRAM/passives/test points, and a B.Cu ground plane.

## Board summary

| Attribute | Value |
|---|---|
| Board outline | 44 x 46 mm |
| Copper | 2 layers |
| FRAM devices | 1x MB85RS64TPNF-G-AME2, 1x MB85RC64TA |
| Power | 3.3 V from carrier J7; no independent regulator |
| Ground | Continuous B.Cu GND zone |
| Connector | J1 1x4 SPI1, J2 1x5 I2C1/CS/power |
| Mechanical support | H1/H2 M2.5 NPTH, carrier-aligned |

## Components

| Ref | Value | Function |
|---|---|---|
| U1 | MB85RS64TPNF-G-AME2 | R1 SPI FeRAM |
| U2 | MB85RC64TA | R2 I2C FeRAM, address 0x50 |
| R1/R2 | 4.7 kOhm | I2C1 SCL/SDA pull-ups to +3V3 |
| R3 | 10 kOhm | R1 active-low chip-select pull-up |
| R4 | 10 kOhm | SPI FRAM WP# pull-up |
| R5 | 10 kOhm | SPI FRAM HOLD# pull-up |
| C1/C2 | 100 nF | Local FRAM decoupling |
| TP1..TP6 | SCK/MISO/MOSI/SCL/SDA/CS# | Bus and chip-select probe points |
| J1 | PinSocket 1x4 | SPI1 board-to-board interface |
| J2 | PinSocket 1x5 | I2C1, R1 CS, 3V3 and GND interface |
| H1/H2 | M2.5 | Mechanical support |

MB85RC64TA address pins A0/A1/A2 are tied low, giving 7-bit address 0x50. Its WP pin is tied low for writable operation. The I2C pull-ups are 4.7 kOhm; the initial bus speed is 100 kHz. Do not increase the bus speed until rise time and timing are measured on the assembled system.

## Carrier mating and alignment

The sockets are on B.Cu and mate with the carrier's top-side male headers:

- Mezzanine J2 (1x5) mates with carrier J7.
- Mezzanine J1 (1x4) mates with carrier J8.

The exact board-coordinate translation is (+50.0,+2.0) mm. Under this transform all connector pad centres and net names match, and H1/H2 align with carrier H5/H6. Fit with M2.5 screws and nominal 8 mm spacers. A 1:1 printed overlay and physical sample-fit are still mandatory before fabrication.

## Validation and limitation

KiCad DRC reports 0 violations and 0 unconnected items after the B.Cu ground plane was added. The autorouter reported 0 unrouted nets. The STEP exporter emitted a self-interference warning for a library socket 3D model; the STEP file exists, but the full connector 3D geometry must be reviewed or replaced before using it as a mechanical sign-off. PCB DRC is unaffected by that 3D-model warning.

No physical mezzanine has been assembled or measured. Connector engagement, underside clearance, I2C rise time, SPI signal integrity, rail transients, and fault injection remain open hardware acceptance tests.
