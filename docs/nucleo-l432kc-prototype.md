# NUCLEO-L432KC prototype wiring and bring-up

Status: engineering prototype specification. Not a claim of physical validation.

## Platform

Use the ST NUCLEO-L432KC as the controller and debug platform. It provides the STM32L432KC, USB power, onboard ST-LINK programming/debugging, and a virtual COM port. External SPI NOR, SPI FRAM, and an independent watchdog/supervisor are required. The custom Rev A PCB is deferred and is not required for the first demonstrator.

The Nucleo and STM32 MCU are listed active by ST. The exact board revision and component markings must still be checked on the physical unit.

## Signal map

| Function | MCU signal | Nucleo header | External connection |
|---|---|---|---|
| SPI clock | PA5 / SPI1_SCK | CN4 A4, pin 8 | NOR SCK and FRAM SCK |
| SPI MISO | PA6 / SPI1_MISO | CN4 A5, pin 7 | NOR DO and FRAM SO |
| SPI MOSI | PA7 / SPI1_MOSI | CN4 A6, pin 6 | NOR DI and FRAM SI |
| NOR chip select | PA4 | CN4 A3, pin 9 | NOR CS# |
| FRAM chip select | PB0 | CN3 D3, pin 6 | FRAM CS# |
| External watchdog input | PB1 | CN3 D6, pin 9 | TPS3828 WDI |
| External reset output | NRST | CN3 pin 3 or CN4 pin 3 | TPS3828 RESET# |
| Fault indicator | PA0 | CN4 A0, pin 12 | Optional LED and series resistor |
| Recovery indicator | PA1 | CN4 A1, pin 11 | Optional LED and series resistor |
| Supply | +3V3 | CN4 pin 14 | All external devices |
| Ground | GND | CN3 pin 4 or CN4 pin 2 | Common ground |
| UART | PA2 / PA15 | Onboard ST-LINK VCP via SB2/SB3 | USB virtual COM; no external UART adapter |

The SPI bus is shared. NOR and FRAM must have independent chip-select signals and must never be selected simultaneously. Begin at the firmware's configured 1 MHz SPI clock. Keep prototype wiring short and use a common ground.

## Board-bridge preflight

Check the actual board revision and bridge markings before changing or connecting anything. Use the current ST UM1956 manual as the authority.

| Bridge / jumper | Prototype setting | Reason |
|---|---|---|
| SB2 | ON | Connects PA2 to the ST-LINK virtual COM path |
| SB3 | ON | Connects PA15 to the ST-LINK virtual COM path |
| SB16 | OFF | Disconnects the I2C bridge path from PA6 |
| SB18 | OFF | Disconnects the I2C bridge path from PA5 |
| SB9 | ON | Keeps ST-LINK reset connected to target NRST |
| JP1 | Fitted for normal USB-powered operation | Supplies target MCU VDD |

Do not assume bridge states from a photo or another board revision. Do not remove JP1 unless a correctly connected ammeter is replacing it for a defined current measurement. Follow UM1956 for any alternate power arrangement.

## External devices

### SPI NOR

The firmware driver targets the Winbond W25Q16JV family: 16 Mbit (2 MiB), 256-byte pages, 4 KiB sectors, 2.7-3.6 V supply. A generic module name is not an approved part specification.

Before approving a module for purchase or connection, record:
- Manufacturer and exact IC marking / orderable suffix.
- Module PCB revision and schematic, if available.
- Whether WP# and HOLD#/RESET# have suitable pull-ups.
- Whether the module contains level shifters, regulators, LEDs, or series resistors.
- Measured supply voltage and the actual JEDEC ID returned by the chip.

Connect VCC to 3.3 V, GND to common ground, CS# to PA4, SCK to PA5, DO to PA6, and DI to PA7. Hold WP# and HOLD#/RESET# inactive high using verified module pull-ups or external pull-ups. Add local 100 nF decoupling if not already present. Do not connect an unknown 5 V module.

### SPI FRAM

Preferred part: RAMXEED MB85RS64T, orderable part MB85RS64TPNF-G-AME2, SOP-8 150 mil. Use a verified SOP-8 adapter.

Connect VDD to 3.3 V, GND to common ground, CS# to PB0, SCK to PA5, SO to PA6, and SI to PA7. Hold WP# and HOLD# inactive high using verified pull-ups. Add local 100 nF decoupling.

The MB85RS64T is specified for 1.8-3.6 V, SPI modes 0 and 3, up to 10 MHz, and 10^13 read/write cycles. The initial 1 MHz bus setting is within the device frequency limit. The firmware recognizes the documented RDID values for the legacy MB85RS64V and active MB85RS64T; physical RDID confirmation remains mandatory.

### External watchdog and reset supervisor

Use TI TPS3828-33DBVR, not TPS3823-33DBVR, for the Nucleo shared-reset arrangement.

| TPS3828 pin | Signal | Connection |
|---|---|---|
| 1 | RESET# | Nucleo NRST |
| 2 | GND | Common ground |
| 3 | MR# | Leave open or tie to VDD when unused, per TI datasheet |
| 4 | WDI | PB1 / D6 |
| 5 | VDD | 3.3 V |

TPS3828 RESET# is open-drain. Provide a 10 kOhm pull-up from NRST to the same 3.3 V rail unless the assembled board's existing pull-up has been positively identified and its value/connection verified. Fit a **1 kOhm pull-down from WDI to GND** at the supervisor. The 10 kOhm value is a conservative prototype starting point; confirm reset rise time and sink current on the bench. Place 100 nF from supervisor VDD to GND near the IC.

The TPS3828's open-drain output is important because the Nucleo reset button also pulls NRST low. TPS3823 has a push-pull reset output and must not be connected directly to this shared reset line. TI's Rev O datasheet states that a high-impedance WDI input generates internal pulses so the watchdog does not assert RESET. Therefore, the external 1 kOhm WDI-to-GND resistor is mandatory if watchdog timeout is to remain active while the MCU pin is high-impedance or held in reset. Firmware leaves the MCU pin high-impedance during early startup, drives it high after engine initialization, and the first successful health-cycle kick creates a falling edge. The external watchdog timeout is nominally 1.6 s; the actual worst-case health-cycle duration must be measured on hardware before watchdog timing is signed off.

## Power and safety

1. Power the Nucleo from USB for normal development.
2. Use the 3.3 V header only within the limits in the current ST board manual. Do not treat the regulator's headline current as a guaranteed budget for every USB cable, thermal condition, or board revision.
3. All external logic must be 3.3 V compatible. Never apply 5 V to STM32 GPIO, the FRAM, or the W25Q16JV supply.
4. With power disconnected, check polarity and resistance between 3.3 V and GND before first power-up.
5. Do not connect USB and an independent supply simultaneously unless the board's documented power-selection procedure is followed.
6. Use ESD precautions when handling bare ICs and adapters.

## Build and bring-up

Configure with -DAEGIS_BOARD_NUCLEO_L432KC=ON. This selects USART2 on PA2/PA15 for the onboard VCP while preserving SPI1 and the selected chip-select/watchdog pins. The Rev A profile remains separate.

1. Inspect board revision, bridge states, external-module markings, pin-1 orientation, and wiring.
2. With all devices disconnected, power the Nucleo and verify 3.3 V.
3. Power down. Connect common ground and the memory devices. Keep the supervisor RESET# disconnected initially.
4. Recheck for shorts, then power up and capture ST-LINK VCP at 115200 8-N-1.
5. Flash the Nucleo factory image. Confirm NOR JEDEC ID, FRAM RDID, storage initialization, and readback.
6. Power down. Connect TPS3828 RESET# to NRST, WDI to PB1, the 1 kOhm WDI pull-down, and the verified reset pull-up. Flash the runtime image.
7. Confirm cold boot, journal load, Golden reference check, telemetry, and a stable watchdog service interval.
8. Only then run controlled chip-select isolation, data corruption, interrupted program/erase, and power-cut tests using recoverable test media.

Never perform power-cut tests on valuable data. Preserve known-good factory/runtime images, firmware hashes, raw UART logs, test media images, and instrument traces.

## Evidence boundary

The Nucleo firmware profile has passed host assertions and clean ARM runtime/factory cross-builds with static ELF/stack checks. No physical NUCLEO-L432KC, external NOR, FRAM, or supervisor test has been recorded in this project evidence. Flashing, UART, SPI, reset, watchdog, current, thermal, and physical fault-injection results remain unverified.
