# AegisMem — Hardware Readiness (Rev B2)

**Disposition: NOT fabrication-ready. NOT physically validated.**

## Prototype path

The recommended first physical demonstrator remains the commercial NUCLEO-L432KC with external SPI NOR, SPI FRAM and TPS3828 supervisor. The carrier PCB is optional; a point-to-point bench harness can validate the firmware before a carrier is fabricated.

## Rev B2 carrier

Location: hardware/kicad/aegismem-nucleo-carrier-rev-b2/

- 62.0 × 48.0 mm, 2 copper layers, 22 footprints.
- 16 connector pad assignments checked against ST UM1956 Rev 6: PASS.
- TPS3828 MR# tied high; R1 reset pull-up, R2 WDI pull-down, R3/R4 memory CS# pull-ups assigned.
- KiCad DRC: **0 rule violations; 37 unconnected pads**. The five silkscreen warnings in the first Rev B2 pass were corrected.
- No routed copper; no native schematic capture; no Gerbers.
- Status LEDs are exposed as PA0/PA1 outputs but not fitted.
- J3/J4 are external 1x6 breakout headers. The named MB85RS64TPNF-G-AME2 is a bare SOP-8 IC; it is not a six-pin module. Breakout wiring must handle WP/HOLD, pin order and local decoupling.
- Do not fabricate or connect until the NUCLEO header orientation is checked against the physical board.

## Rev A standalone board

Historical evidence only. Three 0.12 mm tracks are below the 0.127 mm stated minimum. Four ERC and five DRC checks remain ignored. The DO_NOT_FABRICATE_WITHOUT_SIGNOFF marker remains active.

## Physical gates not run

No NUCLEO-L432KC, NOR, FRAM or TPS3828 hardware was connected or measured. No rail-current, SPI signal-integrity, supervisor timing, power-cut, fault-injection HIL or runtime stack-watermark result exists.

## Go/no-go

- Software/host simulation: PASS.
- ARM target build and static stack analysis: PASS.
- Rev B2 pin mapping: PASS.
- PCB fabrication: NO-GO.
- Physical demonstration: NOT YET VERIFIED.
