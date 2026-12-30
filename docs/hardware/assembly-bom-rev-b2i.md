> **Superseded by Rev B2-J (2026-12-30):** This B2i document describes the earlier PA5/PA6/PA7 SPI routing and SB16/SB18-off assembly constraint. Do not use it for the current B2-J carrier. The current design routes SPI1 on PB3/PB4/PB5; see docs/nucleo-l432kc-prototype.md and hardware/kicad/aegismem-nucleo-carrier-rev-b2j/README.md.

# AegisMem - Assembly and BOM Notes (Rev B2-I)

## Board and power

- Carrier: 2-layer, 62 x 48 mm.
- Logic rail: 3.3 V.
- The carrier mates to the NUCLEO-L432KC CN3/CN4 headers using two 1x15 female sockets.
- Carrier CAD maps J1 to CN3 and J2 to CN4. Both socket footprints are rotated 90 degrees; pad 1 is at the x-minimum end and pad 15 at the x-maximum end.
- Confirm actual physical pin-1 orientation, board revision and SB16/SB18 OFF before connecting.

## Component BOM

See `hardware/kicad/aegismem-nucleo-carrier-rev-b2i/bom.csv` for the placement-oriented list.

Critical manufacturer part numbers:
- U1: TPS3828-33DBVR - 3.3 V watchdog/reset supervisor, DBV SOT-23-5, open-drain RESET#.
- U2: W25Q16RVCNJM - 16-Mbit SPI NOR, 2.7-3.6 V, -40 to +105 C, SOP-8 150 mil.
- U3: MB85RS64TPNF-G-AME2 - 64-Kbit SPI FeRAM, 1.8-3.6 V, -40 to +85 C, SOP-8 150 mil, bare IC.

The NOR selection was updated from W25Q16JV to W25Q16RV after the manufacturer product-termination notice. W25Q16RVCNJM is listed active, but supplier lead time and exact order suffix must be confirmed; the manufacturer lists no longevity commitment. Firmware's JEDEC check EF 70 15 is the W25Q16RV-M device ID for the selected W25Q16RVCNJM MPN. The non-M/Q variant returns EF 40 15.

The FRAM is a bare IC, not a six-pin breakout module. Observe its pin-1 marking and use the board's SOP-8 footprint. Verify the exact suffix and received top marking.

## Assembly order

1. Verify actual NUCLEO revision, component-side CN3/CN4 orientation and SB16/SB18 OFF.
2. Inspect all IC markings and pin-1 orientation against manufacturer drawings.
3. Fit the two 1x15 female sockets and check mechanical alignment against the NUCLEO board.
4. Fit U1/U2/U3, then passives, LEDs, jumpers, test pads and mounting hardware.
5. Inspect solder bridges and solder joints under magnification.
6. Measure resistance from +3V3 to GND before applying power.
7. Apply current-limited 3.3 V and record current.
8. Only then connect the carrier to the NUCLEO.

## Required records

Record board revision, PCB lot, exact MPN/top marking, supplier lot, measured rail voltage/current, NOR JEDEC ID, FRAM read/write result, reset timing, watchdog timing, power-cut outcome, fault-injection outcome and runtime stack high-water mark.

A CAD-clean board is not proof of assembly correctness or functional hardware.
