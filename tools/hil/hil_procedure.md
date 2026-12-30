# AegisMem Rev B2-J laboratory validation procedure

**Scope:** NUCLEO-L432KC + Rev B2-J carrier. This replaces the obsolete Rev A/J3/J4/J5/J6 wiring procedure. It is a procedure, not evidence that a physical board has been assembled or tested.

## Required equipment

- ST NUCLEO-L432KC and Rev B2-J carrier, after independent 1:1 mechanical fit sign-off.
- Current-limited 3.3 V supply or USB power with current measurement.
- ST-LINK/SWD, USB virtual COM, oscilloscope or logic analyser with at least four channels.
- Programmable supply for controlled brownout and a MOSFET power-cut fixture for repeatable storage interruption.
- Recoverable test media; never use production or irreplaceable data.

## Current connector map

- SPI1 SCK PB3 / D13 / CN4-15 / carrier J2.15.
- SPI1 MISO PB4 / D12 / CN3-15 / carrier J1.15.
- SPI1 MOSI PB5 / D11 / CN3-14 / carrier J1.14.
- NOR CS# PA4 / CN4 A3 / carrier J2.9.
- FRAM CS# PB0 / CN3 D3 / carrier J1.6.
- External watchdog WDI PB1 / CN3 D6 / carrier J1.9.
- NRST shared with supervisor RESET#; common 3V3 and GND per the B2-J README.
- USART2 PA2/PA15 is routed through the onboard ST-LINK VCP.

Do not use the obsolete Rev A J3/J4/J5/J6 pin map. Do not change SB16/SB18 for the B2-J PB3/PB4/PB5 SPI route. PB3/D13 shares LD3 through SB15; inspect and measure the SCK waveform with the fitted LED load before deciding whether SB15 must be opened.

## Test sequence

1. **Mechanical inspection:** verify the NUCLEO USB-right orientation, CN3/J1 upper row, CN4/J2 lower row, pin-1 marks, board revision, socket seating and clearances. The committed STEP assembly is carrier-only. Complete a 1:1 print overlay and real module sample-fit before fabrication.
2. **Unpowered checks:** verify no short between +3V3 and GND, correct IC orientation, decoupling placement and connector continuity.
3. **Power-up:** use a conservative current limit. Record supply voltage and current; do not infer whole-node power from the carrier-only SPICE model.
4. **UART:** connect the ST-LINK virtual COM port at 115200 8-N-1. Confirm reset cause, detected NOR/FRAM IDs, selected BOM profiles, VDD and temperature readings, and retained fault records.
5. **Device identity:** selected NOR W25Q16RVCNJM must report EF 70 15; selected MB85RS64TPNF-G-AME2 must match its approved RDID profile. A mismatched device profile must fail closed.
6. **Factory provisioning:** flash only the dedicated destructive factory image on recoverable blank/test media. Confirm journal blanking, wear-counter handling, seven spare-sector erase/readback and committed factory map. Reflash the normal runtime image afterwards.
7. **Runtime boot:** verify Golden reference integrity, journal quorum, task active/backup records, 20-byte telemetry and no unhandled boot fault.
8. **SPI electrical checks:** capture SCK/MOSI/MISO/CS at the carrier connector at 2 MHz. Verify setup/hold, voltage levels, edge quality, no simultaneous chip-select assertion and no unintended bus drive when devices are deselected.
9. **Watchdog:** capture WDI and NRST. Confirm every permitted health checkpoint produces a full high-to-low WDI pulse; stall a critical health path and confirm the TPS3828 reset occurs within its specified min/typ/max envelope.
10. **Fault injection:** enable only the test build with UART fault injection. Use documented FAULT FLIP/BUS/TIMEOUT commands on recoverable test records. Confirm retry versus permanent quarantine, backup validation, journal quorum and explicit fail-closed telemetry.
11. **Power interruption:** interrupt power at each destructive NOR and FRAM transaction boundary. Reboot and verify the old or new committed mapping is selected; no torn data may be returned as valid.
12. **Brownout and soak:** sweep the supply around supervisor thresholds, record reset behavior, then run a multi-hour soak with periodic injected faults and temperature/current logging.
13. **Stack watermark:** record runtime stack high-water over boot, normal operation, scrub, relocation, journal commit and fault-handler paths. Compare with the static 8 KiB stack budget.

## Evidence rules

- Preserve raw scope traces, supply logs, UART logs, firmware ELF hash, board serial/revision, instrument calibration and test scripts.
- Report failures and incomplete tests; do not convert a simulated result into a physical pass.
- Do not order/fabricate the PCB until the open protection, debug-jumper, bulk-capacitor/SPI-test-point and 1:1 fit decisions are reviewed and signed off.
