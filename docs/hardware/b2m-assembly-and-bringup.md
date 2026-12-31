# B2-M assembly and bring-up procedure

## 1. Parts and board orientation

The B2-M assembly consists of:
- NUCLEO-L432KC module;
- B2-M carrier PCB;
- B2-M FRAM redundancy mezzanine;
- two M2.5 screws and nominal 8 mm spacers for the mezzanine supports.

Mount the NUCLEO face-up with its USB connector pointing right. Carrier J1 mates with NUCLEO CN3 (upper row) and carrier J2 mates with CN4 (lower row).

Before installing the NUCLEO, open the following NUCLEO solder bridges:
- SB15: isolate PB3/SPI3 SCK from the LD3 user LED load.
- SB16 and SB18: isolate PB6/PB7 I2C1 from PA6/PA5, which are used by SPI1.

PB3 is also the SWO function. SWO is unavailable while PB3 is assigned to SPI3; SWD remains available on PA13/PA14.

## 2. Mezzanine mounting

Mount the mezzanine above the carrier with components facing away from the carrier and the female sockets on B.Cu facing down.

- Mezzanine J2 (1x5) mates with carrier J7 (1x5).
- Mezzanine J1 (1x4) mates with carrier J8 (1x4).
- Mezzanine H1 aligns with carrier H5.
- Mezzanine H2 aligns with carrier H6.

The CAD translation is +50.0 mm X and +2.0 mm Y. Use M2.5 hardware and nominal 8 mm spacers. Verify the actual socket engagement depth, board separation and component clearance using a 1:1 print and physical sample fit before fabrication.

## 3. Pre-power inspection

1. Inspect solder joints, polarity, package orientation, connector pin 1 and board revisions.
2. Verify SB15/SB16/SB18 are open.
3. With power removed, measure resistance between +3V3 and GND on the carrier and mezzanine.
4. Verify J7/J8 pad-to-pad continuity against the connector tables in the carrier and mezzanine READMEs.
5. Verify R1/R2 are 4.7 kOhm I2C pull-ups; R3/R4/R5 are 10 kOhm pull-ups for R1 CS#/WP#/HOLD#.
6. Verify MB85RC64TA A0/A1/A2 are low and WP is low.
7. Confirm C1/C2 are fitted at the respective FRAM VDD/GND pins.
8. Confirm no 5 V source is connected to J7, J8 or the mezzanine.

## 4. First power-up

1. Use a current-limited 3.3 V supply or the documented NUCLEO power path. Record supply voltage and current before inserting storage devices.
2. Verify the 3.3 V rail at each FRAM package and supervisor.
3. Verify reset release and watchdog service before enabling storage traffic.
4. Start SPI1 and SPI3 at 2 MHz. Start I2C1 at 100 kHz.
5. Confirm R0 and R1 SPI device IDs are supported.
6. Confirm R2 ACKs at 7-bit address 0x50.
7. Run the R2 reversible scratch self-test at 0x1F00..0x1F07. The test must restore the original bytes and is a bus read/write check, not silicon identification.
8. Confirm the factory provisioning image refuses to initialise a new journal/wear baseline unless all three physical FRAM domains are available.
9. After provisioning, confirm normal firmware boots with three domains and reports 3/3.

## 5. Electrical measurements

Capture scope traces at the device pins, not only at the MCU:
- SPI1 SCK/MOSI/MISO and NOR/R1 chip selects during interleaved NOR and R1 transactions;
- SPI3 SCK/MOSI/MISO and R0 chip select;
- I2C1 SCL/SDA rise and fall times with the fitted 4.7 kOhm pull-ups and actual board capacitance;
- 3.3 V rail ripple, startup ramp, transient droop and supervisor reset threshold;
- reset and watchdog timing during normal service and fault recovery.

Do not increase SPI or I2C frequency until the measured setup/hold, rise/fall and ringing margins meet the selected device datasheets and board-level design limits.

## 6. Fault-injection acceptance

Run each test with a known-good provisioned journal and captured raw logs:

| Injection | Required result |
|---|---|
| Remove/fail R0 only | R1+R2 quorum loads and commits |
| Remove/fail R1 only | R0+R2 quorum loads and commits; NOR remains available |
| Remove/fail R2 only | R0+R1 quorum loads and commits |
| Fail any two FRAM devices | No journal commit and no NOR erase |
| SPI3 failure | R1+R2 quorum remains; NOR path remains available |
| I2C1 failure | R0+R1 quorum remains; NOR path remains available |
| SPI1 failure | R0+R2 journal quorum may remain, but NOR payload is unavailable; ECRG must defer relocation |
| NOR die failure | Preserve journal evidence; do not invent a verified payload source |
| Common 3.3 V loss | Recovery after power return must select only a complete 2-of-3 generation |
| MCU reset/power cut at each write boundary | No torn generation is accepted; wear counters never permit an unrecorded NOR erase |

Also test stuck-low/high SDA/SCL, NACK, stuck SPI MISO, chip-select contention, write-protect faults, repeated brownout and watchdog reset. Record whether the failure is detected, whether quorum survives, and whether ECRG returns DEFER, REJECT or an authorized action.

## 7. Sign-off boundary

A successful KiCad ERC/DRC, host test or ARM build is not a substitute for the physical tests above. Do not label B2-M hardware-accepted or fabrication-approved until connector fit, stack clearance, rail behaviour, bus timing, reset/watchdog behaviour, FRAM/NOR fault injection and power-cut recovery have been measured and reviewed.

## NUCLEO-L432KC solder-bridge configuration

Before mating the carrier to the NUCLEO-L432KC, verify these board-level solder bridges are OPEN:

- **SB15** disconnects the on-board user LED load from PB3, which is used as SPI3_SCK for journal replica R0.
- **SB16 and SB18** isolate the PA5/PA6 SPI1 routing from the PB7/PB6 I2C1 routing. Leaving the default links fitted can couple the NOR/R1 SPI1 signals to the R2 I2C1 bus and defeats the intended bus separation.

This is a required assembly configuration, not an optional optimization. Verify the bridge state visually and with an unpowered continuity check before first power-up. The firmware pin-map test and carrier CAD connector map do not measure the solder-bridge state on a physical NUCLEO board.

Reference: STMicroelectronics [UM1956, STM32 Nucleo-32 boards (MB1180)](https://www.st.com/resource/en/user_manual/dm00231744.pdf), solder-bridge configuration table and NUCLEO-L432KC schematic. See also the [STM32L432KC datasheet](https://www.st.com/resource/en/datasheet/stm32l432kc.pdf) for the MCU alternate-function mapping.
