# Datasheet Verification — Historical Rev A baseline and current Rev B2-J addendum

> **Revision warning:** This is a composite record. The initial Rev A component sections below are historical and are not the current NUCLEO carrier configuration. The current design is Rev B2-J: STM32L432KC / W25Q16RVCNJM / MB85RS64T / TPS3828-33DBVR. The later Rev B2-J sections below supersede the earlier Rev A component selection where they conflict. This document is not fabrication sign-off; exact received part markings, lots and physical behaviour remain unverified.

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
- Verified against the manufacturer datasheets: W25Q16RV non-M/Q (-IQ/-JQ) returns EF 40 15; W25Q16RV-M (-IM/-JM) returns EF 70 15. The selected W25Q16RVCNJM is the M option, so the approved firmware profile must expect EF 70 15. Sources: [Winbond W25Q16RVCNJM product page](https://winbond.com/hq/product/code-storage-flash/qspi-nor/w25q-rv/?__locale=en&partNo=W25Q16RVCNJM), [W25Q16RV standard datasheet Rev J](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8919/W25Q16RV.pdf), [W25Q16RV_DTR datasheet Rev B](https://www.marthel.pl/katalog/W25Q16RV_DTR%20RevB%2005092024.pdf).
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

## U3 - MB85RS64V (legacy Rev A) / MB85RS64T (preferred Nucleo prototype)

The optional Rev A schematic still contains MB85RS64V. The Nucleo prototype BOM selects the active MB85RS64T, orderable SOP-8 part MB85RS64TPNF-G-AME2. RAMXEED currently lists MB85RS64V as NRND and MB85RS64T as an active product.

Sources: RAMXEED MB85RS64T DS501-00051-3v2-E and Fujitsu/RAMXEED MB85RS64V DS501-00015-5v0-E.

Verified:
- Both parts are 64 Kbit = 8192 × 8 bits = 8 KiB and use the same SPI command/address model.
- Both support SPI modes 0 and 3 and use RDID opcode 0x9F.
- MB85RS64V: 3.0–5.5 V, up to 20 MHz, 10^12 read/write cycles; RDID 04 7F 03 02.
- MB85RS64T: 1.8–3.6 V, up to 10 MHz, 10^13 read/write cycles; RDID 04 7F 23 03.
- Both SOP-8 pin assignments: 1 CS, 2 SO, 3 WP, 4 GND, 5 SI, 6 SCK, 7 HOLD, 8 VDD.
- Firmware now accepts only these two documented 64-Kbit IDs and rejects unknown product IDs.

Open:
- Confirm the purchased MB85RS64T marking and RDID on physical hardware.
- Review status-register protection and write-protect pin behavior on the exact device.
- The optional Rev A schematic/BOM still uses the legacy V variant and must be migrated before any Rev A fabrication review.
- Confirm six journal slots and serialized record size fit within 8192 bytes.

Manufacturer sources:
- https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v2-E.pdf
- https://www.ramxeed.com/products/feram/feram-products.html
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
| U3 | MB85RS64V (Rev A) / MB85RS64T (Nucleo) | Firmware accepts both documented IDs; Nucleo uses active T variant; physical ID/protection verification pending |
| U4 | TPS3823-33DBVR (Rev A) | Push-pull RESET is isolated from the Nucleo reset button in the custom schematic; Rev A reset-path review remains open |
| U4-Nucleo | TPS3828-33DBVR | Open-drain RESET selected for shared Nucleo NRST; physical pull-up, reset timing and watchdog margin still require measurement |
| R14 | Shunt | Not measurable by MCU on Rev A |
| D1–D3/SW1 | LED/switch | Exact orderable MPNs unspecified |
| PCB | Rev A | Prototype-only; not approved for fabrication or production |

No hardware fabrication approval is granted.


## NUCLEO-L432KC prototype supervisor selection

Use **TPS3828-33DBVR** for the Nucleo prototype. TI specifies an active-low open-drain RESET output, 3.3-V variant, 200-ms reset delay and 1.6-s watchdog timeout. The open-drain output can share the Nucleo NRST line with its on-board reset button, provided the reset line has a valid pull-up. The 5-pin SOT-23 pinout is RESET=1, GND=2, MR=3, WDI=4, VDD=5. TI Rev O section 7.3.4 states that WDI high-impedance generates internal pulses to prevent watchdog reset; add 1 kOhm from WDI to GND when timeout monitoring must remain active through MCU reset/boot. The first firmware service edge must be falling. TI permits MR to be left unconnected or tied to VDD when unused. The open-drain RESET output requires a pull-up; the Nucleo prototype guide specifies a 10 kOhm starting value subject to physical reset-rise and sink-current verification. See [TI TPS3828-33DBVR](https://www.ti.com/product/TPS3828/part-details/TPS3828-33DBVR) and the [TPS382x datasheet](https://www.ti.com/lit/ds/symlink/tps3828.pdf).

Do **not** substitute TPS3823-33DBVR on the Nucleo shared NRST line: TI specifies its RESET output as active-low push-pull, which is not suitable for directly sharing a line that the Nucleo reset button also drives low. The optional custom Rev A schematic currently uses TPS3823-33DBVR differently: its SW1 button drives the supervisor's MR input, while the supervisor RESET output alone drives MCU NRST. That Rev A arrangement is separate from the Nucleo wiring and still requires its own design review.


## U2 ? W25Q16RV (current Rev B2-J)

The Rev B2-J BOM selects **Winbond W25Q16RVCNJM**. Winbond's product page identifies this exact orderable part as a 16-Mbit W25Q-RV device, 2.7?3.6 V, ?40 ?C to +105 ?C, SOP-8, 150-mil. The 150-mil package is consistent with the B2-J `SOIC-8_3.9x4.9mm_P1.27mm` footprint; the earlier concern that this exact MPN might require a 208-mil footprint is not supported by the manufacturer's part page.

The standard W25Q16RV datasheet Revision J (2026-04-01) specifies the non-M/Q device ID 0x4015 and explicitly directs M-option devices to the separate DTR datasheet. The W25Q16RV_DTR datasheet Revision B (2024-04-09) lists W25Q16RV-M device ID 0x7015. The selected W25Q16RVCNJM ordering code is the M option, so its expected three-byte JEDEC response is EF 70 15. The firmware RV-M profile and HIL fixture require EF 70 15; EF 40 15 is the non-M/Q response and is deliberately rejected for this BOM. The driver module retains the historical w25q16jv filename for source compatibility, but the selected profile is explicitly RV-M.

Verified from manufacturer documentation:
- Exact MPN and package: `W25Q16RVCNJM`, SOP-8, 150 mil.
- Supply and temperature: 2.7?3.6 V; ?40 ?C to +105 ?C.
- Capacity and geometry: 16 Mbit / 2 MiB; 256-byte pages; 4-KiB sectors.
- Selected RV-M JEDEC ID: `EF 70 15` using opcode `9Fh`; non-M/Q RV option: `EF 40 15`.
- Driver command subset: JEDEC ID (`9Fh`), read status (`05h`), write enable (`06h`), read (`03h`), page program (`02h`) and sector erase (`20h`).

Still open:
- Read the actual device marking and JEDEC ID on the assembled board; this has not been done because no physical target is available.
- Confirm the exact purchased lot/datasheet revision and review status-register protection, power-up sequencing and timing limits against the purchased part before fabrication sign-off.
- Verify program/erase behaviour and timeout margins on the physical device; host-side SPI models are not electrical validation.

Manufacturer references:
- [Winbond W25Q16RVCNJM product specification](https://winbond.com/hq/product/code-storage-flash/qspi-nor/w25q-rv/?__locale=en&partNo=W25Q16RVCNJM)
- [W25Q16RV datasheet, Revision J, 2026-04-01](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8919/W25Q16RV.pdf)
