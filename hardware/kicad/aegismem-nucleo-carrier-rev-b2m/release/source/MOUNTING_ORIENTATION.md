# B2-M carrier and redundancy-mezzanine mounting

## NUCLEO orientation

Mount the NUCLEO-L432KC face-up on the carrier with the USB connector pointing right. J1 mates with CN3 (upper row) and J2 mates with CN4 (lower row). The carrier silkscreen identifies this orientation.

For B2-M, open NUCLEO solder bridges SB15, SB16 and SB18 before power-up:
- SB15 removes the LD3 load from PB3/SPI3 SCK.
- SB16/SB18 isolate PB6/PB7 I2C1 from PA6/PA5, which carry SPI1.

SWD remains available on PA13/PA14. SWO is not available while PB3 is used as SPI3 SCK.

## Mezzanine orientation

Mount the B2-M redundancy mezzanine above the carrier with its component side facing away from the carrier and its female sockets on B.Cu facing down. Mezzanine J2 mates with carrier J7; mezzanine J1 mates with carrier J8.

The coordinate transform is:
- X_mezz + 50.0 mm = X_carrier
- Y_mezz + 2.0 mm = Y_carrier

This aligns all nine connector pads and the two mechanical supports:
- H1 (16,2) -> carrier H5 (66,4)
- H2 (16,42) -> carrier H6 (66,44)

Use M2.5 screws with nominal 8 mm spacers. Do not treat the CAD transform as a completed fit test: print a 1:1 board outline, verify the connector pitch and polarity against the actual NUCLEO/carrier, and check the underside component clearance before fabrication.
