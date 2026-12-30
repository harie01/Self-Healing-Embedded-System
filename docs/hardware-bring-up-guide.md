# AegisMem Rev A hardware bring-up guide

> **Power warning:** J3 accepts regulated 3.3 V only. Rev A has no onboard regulator, reverse-polarity protection or input TVS. Never apply 5 V.

## 1. Board contents

- U1 ? STM32L432KCU6 MCU.
- U2 ? W25Q16JV-compatible 2-MiB SPI NOR.
- U3 ? MB85RS64V 8-KiB SPI FRAM.
- U4 ? TPS3823-33 supervisor and external watchdog.
- J5 ? removable NOR chip-select link.
- J6 ? removable FRAM chip-select link.
- D3 ? power indicator; D1 ? fault; D2 ? recovered.
- SW1 ? manual supervisor reset.
- J1 ? SWD header; J2 ? UART header.

## 2. Before first power

1. Inspect U1?U4 solder joints and nearby passives under magnification.
2. With power disconnected, check resistance between J3 3V3 and GND. Investigate a low-resistance short before applying power.
3. Fit the J5 and J6 links for normal storage operation.
4. Use a regulated 3.3-V bench supply with a current limit appropriate to the measured board load. Start conservatively and monitor the supply. Do not assume a current draw before measuring it.
5. Verify J3 polarity from the board silkscreen and schematic before switching on.

No board has been assembled or physically powered as part of the current verification record. These are bring-up instructions, not a report of completed bench tests.

## 3. Current measurement across R14

R14 is a 0.1-ohm series shunt. TP1 and TP2 expose the two sides of the shunt.

Measure the voltage drop in millivolts across TP1 and TP2. Then:

- Current in mA = measured millivolts / 0.1 ohm.
- For this shunt, current in mA = measured millivolts x 10.
- Shunt power in watts = current in amperes squared x 0.1 ohm.

Example only: 3.5 mV corresponds to 35 mA and 0.0001225 W (0.1225 mW) in the shunt. This is a calculation example, not a measured board result.

The MCU has no calibrated external current-measurement circuit. UART diagnostics correctly report current as NA.

## 4. SWD and UART

Connect an ST-Link-compatible programmer to J1 according to the schematic and programmer reference. Connect GND, SWDIO, SWCLK and NRST. Do not connect a second power source through the programmer while J3 is powering the board unless the programmer and board power arrangement have been checked.

Connect a 3.3-V logic USB-UART adapter to J2:

| J2 pin | Signal | Adapter |
|---|---|---|
| 1 | +3V3 | Leave unconnected when powered from J3 |
| 2 | GND | GND |
| 3 | UART_TX | RX |
| 4 | UART_RX | TX |

Use 115200 baud, 8 data bits, no parity, 1 stop bit.

Expected diagnostic fields are:

~~~text
=== AegisMem Rev A (STM32L432KCU6) ===
RESET CAUSE  : 0x........
NOR JEDEC ID : 0x00EF4015
FRAM RDID    : 0x047F0302
VDD (mV hex) : NA
MCU DIE dC   : NA
CURRENT (mA) : NA (Rev A bare R14 shunt)
ENGINE BOOT: PASS
~~~

The one-time factory image prints FACTORY PROVISION: PASS instead of ENGINE BOOT: PASS.

The NA fields are intentional. Rev A firmware does not have a calibrated ADC path for VDD, MCU die temperature or current. Do not replace them with assumed values.

## 5. First storage provisioning

The normal runtime image does not format blank media. Use the separate one-time factory image described in docs/first-boot-provisioning.md. The factory image imports any valid prior journal wear counters, initializes/repairs the dual-slot FRAM wear record, clears the six journal slots, erases and verifies all spare NOR blocks, then provisions Golden/active/backup records. After provisioning, power down and flash the normal runtime image. Do not leave the factory image installed for normal operation.

## 6. HIL runner

Install pyserial, then connect the UART adapter:

~~~powershell
python -m pip install pyserial
python tools/hil/hil_runner.py --port COM5 --baud 115200 --timeout 3
~~~

Replace COM5 with the actual serial port. The runner checks the NOR and FRAM identifiers and validates the CRC32C on a received 20-byte telemetry packet. It does not measure current, temperature or physical recovery time.

Run the mock self-test without hardware:

~~~powershell
python tools/hil/hil_runner.py --mock
~~~

A mock pass verifies the decoder only. It is not a hardware test.

## 7. Fault-injection order

Only after normal boot and storage readback succeed:

1. Verify UART banner and telemetry CRC.
2. Capture SCK, MOSI, MISO and both chip-select signals with a logic analyzer.
3. Remove J5 to test NOR communication loss; restore it before proceeding.
4. Remove J6 to test FRAM communication loss; restore it before proceeding.
5. Test controlled data corruption using a documented fixture.
6. Test interrupted page program and sector erase with a controlled power-cut fixture.
7. Measure reset and WDI timing on the oscilloscope.
8. Fill a RAM stack watermark and measure the high-water mark under fault conditions.

Do not pull storage links or interrupt power while data is being written without a defined recovery test and a recoverable test image.

## 8. Known limitations

- J3 is a bare regulated 3.3-V input.
- R14 is a passive shunt; current is not reported by firmware.
- No external temperature sensor is fitted; temperature telemetry remains NA.
- NOR block 0 is protected by firmware policy, not hardware write protection.
- The MCU .golden_core section is an 80-byte integrity anchor, not an executable recovery bootloader.
- Exact orderable MPN suffixes and PCB fabricator capabilities remain open.
- Physical bring-up and HIL are outstanding.
