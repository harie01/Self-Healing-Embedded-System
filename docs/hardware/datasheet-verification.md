# Datasheet Verification — AegisMem Rev A

Status: PARTIAL. This is not fabrication sign-off. Facts below are limited to manufacturer material that has been inspected; unresolved suffix/revision details remain open.

## U1 — STM32L432KCU6

Sources: ST DS11451 Rev 4; ST reference manual RM0394 Rev 5 (December 2024).

Verified:
- STM32L432KC family supports up to 256 KiB Flash and 64 KiB SRAM; confirm exact ordered part density before freezing linker layout.
- UFQFPN32 pinout confirms PA0 pin 6, PA1 pin 7, PA4 pin 10, PA5 pin 11, PA6 pin 12, PA7 pin 13, PB0 pin 14, PB1 pin 15, PA9 pin 19, PA10 pin 20, PA13 pin 23, PA14 pin 24, PH3/BOOT0 pin 31 and NRST pin 4.
- BOOT0 selection uses PH3/BOOT0 or option-bit configuration.
- RM0394 identifies MSI 4 MHz as reset SYSCLK; family AHB/APB maximum is 80 MHz.

Open:
- Verify exact order code/density, RCC/SPI1/USART1/GPIO/ADC register setup, SysTick, vector table and Flash option-byte protection against RM0394.
- Verify actual linker map and stack/RAM margin.

Manufacturer sources:
- https://www.st.com/resource/en/datasheet/stm32l432kc.pdf (DS11451 Rev 4; UFQFPN32 pinout pp. 51–54; boot mode overview)
- https://www.st.com/resource/en/reference_manual/rm0394-stm32l41xxx42xxx43xxx44xxx45xxx46xxx-advanced-armbased-32-bit-mcus-stmicroelectronics.pdf (RM0394 Rev 5)

## U2 — W25Q16JV

Source: Winbond W25Q16JV family datasheet. The official documentation portal currently lists a W25Q16JV datasheet updated 2026-06-01. The earlier independent scratch audit inspected Revision G (2018). Do not combine revisions without recording the exact PDF revision.

Verified:
- 16 Mbit = 2 MiB; 256-byte pages; 4-KiB sector erase; supply 2.7–3.6 V.
- Page Program must not cross a 256-byte page boundary.
- Earlier Rev G inspection recorded JEDEC EF 40 15 for -IQ/-JQ and EF 70 15 for -IM/-JM. Confirm this against the exact approved suffix/revision before release.
- BOM entry W25Q16JVSS is not a complete orderable MPN.

Open:
- Exact package/temperature/option suffix and purchased reel MPN.
- Exact datasheet revision.
- Status register and protection behavior for that suffix; do not invent program/erase fail bits.
- WEL set/clear, BP/TB/SEC/CMP protection, tPP/tSE maximums and power-up CS requirements.
- Driver must accept only the JEDEC IDs associated with approved parts.

Manufacturer sources:
- https://www.winbond.com/hq/support/documentation/?__locale=en&category=%2F.categories%2Fresources%2Fdatasheet%2F&family=%2Fproduct%2Fcode-storage-flash%2Fqspi-nor%2Findex.html&line=%2Fproduct%2Fcode-storage-flash%2Findex.html&pno=W25Q16JVSSIQ
- https://www.winbond.com/pdf-c9/w25q16jvssiq.pdf

## U3 — MB85RS64V

Source: Fujitsu Semiconductor DS501-00015-5v0-E, dated June 2015.

Verified:
- 64 Kbit = 8192 x 8 bits = 8 KiB.
- SPI modes 0 and 3; maximum SPI frequency 20 MHz; supply 3.0–5.5 V.
- Pins: 1 CS, 2 SO, 3 WP, 4 GND, 5 SI, 6 SCK, 7 HOLD, 8 VDD.
- Status register includes WPEN, BP1/BP0 and WEL.
- WEL is set by WREN and reset after power-on, WRDI, and rising CS after WRSR or WRITE.

Open:
- Verify exact SOP-8 footprint, full status-register protection behavior and RDID bytes against the driver.
- Confirm six journal slots and serialized record size fit within 8192 bytes.

Manufacturer source:
- https://www.fujitsu.com/uk/Images/MB85RS64V.pdf

## U4 — TPS3823-33DBVR

Source: TI TPS382x datasheet SLVS165O, Revision O, revised March 2025.

Verified:
- TPS3823 provides active-low reset, manual reset and WDI watchdog input.
- Nominal watchdog timeout is 1.6 s; reset delay is 200 ms.
- If WDI remains high or low beyond timeout, reset is triggered.
- TI states that if WDI is left floating, the device generates internal pulses to prevent unintended watchdog reset. WDI must be driven high or low for a watchdog error to assert.
- TPS3823-33 is the 2.93-V threshold variant; confirm exact orderable suffix/marking.

Provisional Rev A firmware policy:
- Keep PB1/WDI high impedance during reset and early peripheral initialization, using TI's documented floating-input behavior.
- Once engine and health loop are operational, explicitly configure WDI as output and generate edges only after a complete successful health cycle.
- Target 250-ms service interval; enforce a maximum interval below the minimum watchdog timeout from the electrical-characteristics table, not merely below nominal 1.6 s.
- Never service WDI from SPI/NOR poll loops, delay functions, UART waits or generic driver callbacks.
- A failed health cycle must not be followed by a watchdog edge.
- Confirm exact minimum/maximum timing limits before HIL acceptance criteria are frozen.

Manufacturer sources:
- https://www.ti.com/lit/ds/symlink/tps3825.pdf (SLVS165O Rev O; pin functions p. 4, electrical/timing tables pp. 5–8, functional modes pp. 14–15)
- https://www.ti.com/product/TPS3823

## Board-level limitations

- R14 is a 0.1-ohm series shunt with TP1/TP2 only. No amplifier or MCU differential measurement path exists on Rev A; firmware current telemetry must be NA.
- No external temperature sensor exists. Internal MCU sensor may only be reported as calibrated die-temperature estimate, not ambient/PCB temperature.
- J3 is regulated 3.3-V input only; no onboard regulator, reverse-polarity protection or TVS. Bench power must be current-limited with verified polarity.
- LED and tactile-switch orderable MPNs are unspecified.
- PCB fab capability for 0.12-mm track width and 0.20-mm clearance remains unconfirmed.

## Sign-off matrix

| Ref | Component | Status |
|---|---|---|
| U1 | STM32L432KCU6 | Package pinout and family resources checked; register-level review pending |
| U2 | W25Q16JV | Family behavior partly checked; exact MPN/revision and protection details open |
| U3 | MB85RS64V | Datasheet located; exact RDID driver mapping and protection review open |
| U4 | TPS3823-33DBVR | WDI policy provisionally decided from TI Rev O; timing limits and board reset path need sign-off |
| R14 | Shunt | Not measurable by MCU on Rev A |
| D1–D3/SW1 | LED/switch | Exact orderable MPNs unspecified |
| PCB | Rev A | Prototype-only; not approved for fabrication or production |

No hardware fabrication approval is granted.
