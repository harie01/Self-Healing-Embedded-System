# NUCLEO-L432KC prototype wiring — Rev B2-J

**Current wiring authority:** hardware/kicad/aegismem-nucleo-carrier-rev-b2j/README.md and docs/board-portability.md. This guide describes the current B2-J profile, not the earlier PA5/PA6/PA7 prototype.

## Platform and firmware

Use the ST NUCLEO-L432KC with the default NUCLEO-L432KC firmware profile. The target runs at the 4 MHz MSI reset clock, uses SPI1 at 2 MHz, USART2 PA2/PA15 through the onboard ST-LINK VCP, and the independent TPS3828-33 supervisor.

## Signal map

| Function | MCU signal | Nucleo header | Carrier connection |
|---|---|---|---|
| SPI SCK | PB3 / SPI1_SCK / D13 | CN4-15 | NOR + FRAM SCK |
| SPI MISO | PB4 / SPI1_MISO / D12 | CN3-15 | NOR DO + FRAM SO |
| SPI MOSI | PB5 / SPI1_MOSI / D11 | CN3-14 | NOR DI + FRAM SI |
| NOR chip select | PA4 | CN4 A3 / pin 9 | NOR CS# |
| FRAM chip select | PB0 | CN3 D3 / pin 6 | FRAM CS# |
| Watchdog input | PB1 | CN3 D6 / pin 9 | TPS3828 WDI |
| Reset | NRST | CN3-3 or CN4-3 | TPS3828 RESET# |
| Fault indicator | PA0 | CN4 A0 / pin 12 | Optional LED output |
| Recovery indicator | PA1 | CN4 A1 / pin 11 | Optional LED output |
| +3V3 | +3V3 | CN4-14 | Carrier supply |
| Ground | GND | CN3-4 or CN4-2 | Common ground |
| UART | PA2 / PA15 | ST-LINK VCP via SB2/SB3 | USB virtual COM |

The shared SPI bus must use independent NOR and FRAM chip-selects. Never assert both chip-selects together. PA5/PA6/PA7 are not carrier SPI signals in Rev B2-J.

## Bridge and loading checks

- SB2/SB3: retain the documented ST-LINK VCP connections for USART2.
- SB16/SB18: do not change these solely for B2-J SPI; they affect separate PA5/PA6 Arduino/I2C routes.
- SB15: PB3/D13 shares the onboard LD3 LED load. Inspect the exact board revision and measure the SCK edge at the carrier. Open SB15 only if the measured waveform fails the signal-integrity acceptance limits.
- Do not assume bridge states from another NUCLEO revision. Use ST UM1956 for the exact fitted board.

## External devices

**NOR:** Winbond W25Q16RVCNJM (W25Q16RV-M), 16 Mbit, SOP-8 150 mil, 2.7–3.6 V. The selected M-option JEDEC ID is EF 70 15. The non-M/Q EF 40 15 variant is not the selected BOM part. Hold WP# and HOLD#/RESET# inactive high using verified pull-ups; provide local decoupling.

**FRAM:** RAMXEED MB85RS64T, orderable part MB85RS64TPNF-G-AME2, SOP-8 150 mil. Connect CS# to PB0, SCK to PB3, SO to PB4, SI to PB5. Hold WP# and HOLD# inactive high and provide local decoupling.

**Supervisor:** TI TPS3828-33DBVR. RESET# is open-drain and shares NUCLEO NRST; verify the reset pull-up on the assembled board. Connect WDI to PB1 and fit the 1 kOhm WDI-to-GND pull-down. The selected supervisor's watchdog timeout is 0.9 s minimum, 1.6 s typical and 2.5 s maximum. Do not treat 1.6 s as a guaranteed timeout.

## Factory provisioning

The factory image is destructive. It initializes the FRAM journal and dual-copy wear metadata, erases/verifies the seven spare NOR sectors, and provisions the Golden reference cache plus task active/backup blocks. If a valid current-format journal or wear record exists, its erase counters are preserved. If neither is valid, the factory image establishes a new zero-count baseline; back up any unknown media before running it.

## Bring-up sequence

1. Inspect the NUCLEO revision, bridge state, carrier connector orientation, IC markings and polarity.
2. With carrier disconnected, verify 3.3 V and ground on the NUCLEO.
3. Power down, connect the carrier and confirm no 3.3 V-to-GND short.
4. Capture ST-LINK VCP at 115200 8-N-1.
5. Flash the factory image; confirm NOR EF 70 15, FRAM RDID, wear metadata initialization, spare erase/readback and factory map commit.
6. Flash the runtime image; confirm cold boot, Golden cache verification, FRAM journal load, telemetry and retained-fault diagnostics.
7. Measure PB3/PB4/PB5 at the carrier, WDI/RESET timing, IWDG reset timing and complete recovery-cycle latency with a logic analyser.
8. Run controlled power-cut, NOR/FRAM fault, backup corruption and watchdog fault-injection tests only on recoverable test media.

**Validation boundary:** host tests, virtual SPI-board HIL and ARM cross-builds do not substitute for the physical checks in steps 7–8. No physical board measurement is claimed by this guide.
