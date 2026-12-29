# AegisMem — Physical Hardware Architecture & Datasheet-Backed Design

**Track:** EC-02 — Self-Healing Embedded Systems When Memory Hardware Fails Permanently  
**Team:** The Maniacs | Panimalar Engineering College, ECE  
**Design Power Constraint:** $\le 2.0\text{ W}$ (EC-02 Official Requirement)

> **Revision-control warning:** The component-selection and electrical tables in Sections 1, 2, 4 and 5 originated from an earlier Rev-A concept and contain legacy part numbers/operating assumptions. For the current Rev B2-J carrier, use `hardware/kicad/aegismem-nucleo-carrier-rev-b2j/bom.csv`, its KiCad README/schematic, current firmware configuration and the corrected Section 3 below. Do not use the legacy tables as current procurement or power-compliance evidence without revalidation.

---

## 1. Component Selection (Verified COTS Datasheets)

The following component-selection table is a historical Rev-A concept record, not the current Rev B2-J BOM or power-compliance evidence. The current B2-J parts and the conditional complete-node USB power envelope are defined in Section 3.

| Subsystem | Part Number | Manufacturer | Key Verified Datasheet Specifications | Why Chosen for AegisMem | Primary Datasheet URL |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Host MCU** | **STM32L432KC** (Nucleo-L432KC for bench) | STMicroelectronics | ARM Cortex-M4 @ 80 MHz, 256 KB internal Flash, 64 KB SRAM, 1.71–3.6 V, **84 µA/MHz** run (~6.7 mA @ 80 MHz), 1.0 µA Stop 2, 28 nA Standby, -40 °C to +85/+125 °C | Ultra-low power (~22 mW active at 3.3 V), hardware CRC peripheral, MPU (Memory Protection Unit) for Golden-Core isolation, easy SPI + UART peripherals | [ST STM32L432KC](https://www.st.com/en/microcontrollers-microprocessors/stm32l432kc.html) |
| **TMR Metadata Memory** | **MB85RS64V** (64-Kbit = 8 KB SPI FRAM) | Fujitsu / RAMXEED | 8,192 × 8-bit, SPI up to **20 MHz**, zero write wait-time, **$10^{12}$ read/write cycles/byte**, 3.0–5.5 V, **1.5 mA typ @ 20 MHz**, 10 yr @ 85 °C / >200 yr @ 35 °C | Eliminates Flash metadata wear-out completely. Holds 3 TMR copies of `aegis_fault_map_t` (336 B = 4.1% of chip) with instant atomic byte writes and no sector erase delay | [Fujitsu MB85RS64V PDF](https://www.fujitsu.com/uk/Images/MB85RS64V.pdf) |
| **Multi-Slot Task Storage** | **W25Q16JV** (16-Mbit = 2 MB SPI NOR Flash) | Winbond | 512 × 4-KB erasable sectors, 256-B pages, 2.7–3.6 V, $\ge 100{,}000$ P/E cycles/sector, 20 yr retention, `tPP` = 0.4 ms typ (3 ms max), `tSE` (4 KB) = 45 ms typ (400 ms max), `ICC5/6` = 20 mA typ / 25 mA max | Inexpensive, abundant COTS non-volatile memory providing 512 independent 4-KB sectors so AegisMem can maintain active banks, backup banks, and a large spare pool | [Winbond W25Q16JV](https://www.digikey.com/htmldatasheets/production/3221237/0/0/1/w25q16jv.html) |
| **External Watchdog & Supervisor** | **TPS3823-33DBVR** | Texas Instruments | SOT-23-5 (2.9 × 2.8 mm), fixed **200 ms** power-on reset delay, **1.6 s** typ watchdog timeout (`WDI`), manual reset (`/MR`), -40 °C to +125 °C, ~15–25 µA quiescent | Hardware-independent reset supervisor that recovers the MCU from hard CPU lockups or brownouts without relying on internal software timers | [TI TPS3823](https://www.ti.com/product/TPS3823) |
| **Low-Power Telemetry Link** | **UART-to-USB / SX1278 LoRa (optional)** | Generic / Semtech | 3.3 V UART @ 9600–115200 bps (bench: ST-LINK VCP; field: low-duty-cycle LoRa/UHF transceiver) | Demonstrates AegisMem's compact **20-byte binary delta-telemetry** over constrained, slow, or intermittent links | — |

---

## 2. Electrical Connections & Bus Architecture (3.3 V Single Rail)

All digital devices share a regulated **3.3 V** rail (decoupled with 100 nF X7R ceramic capacitors within 3 mm of every `VCC` pin + 10 µF bulk capacitor) and a common ground plane.

| STM32L432KC Pin | Net Name | Connected Device Pin(s) | Function & Protection |
| :--- | :--- | :--- | :--- |
| `PA5` (SPI1_SCK) | `SPI1_SCK` | W25Q16JV Pin 6 (`CLK`), MB85RS64V Pin 6 (`SCK`) | Shared SPI Clock (up to 20 MHz, Mode 0) |
| `PA6` (SPI1_MISO) | `SPI1_MISO` | W25Q16JV Pin 2 (`DO`), MB85RS64V Pin 2 (`SO`) | Shared SPI MISO (33 Ω series damping) |
| `PA7` (SPI1_MOSI) | `SPI1_MOSI` | W25Q16JV Pin 5 (`DI`), MB85RS64V Pin 5 (`SI`) | Shared SPI MOSI |
| `PA4` (GPIO_OUT) | `CS_NOR_N` | W25Q16JV Pin 1 (`/CS`) | Active-low Chip Select (10 kΩ pull-up to 3.3 V) |
| `PB0` (GPIO_OUT) | `CS_FRAM_N` | MB85RS64V Pin 1 (`/CS`) | Active-low Chip Select (10 kΩ pull-up to 3.3 V) |
| `PB1` (GPIO_OUT) | `WDI_PULSE` | TPS3823 Pin 4 (`WDI`) | Watchdog kick pulse (< 1.6 s interval) |
| `NRST` | `SYS_RST_N` | TPS3823 Pin 1 (`/RESET`) | Hardware supervisor reset line |
| `PA2` / `PA15` (USART2) | `UART_TX / RX` | Telemetry Transceiver / Ground Station | 20-byte binary delta-telemetry + fault injection CLI |

---

## 3. Power Budget Analysis — Rev B2-J Evidence Gate

> **Supersedes the legacy 0.276 W table below.** That table used a different component set and operating assumptions. It is not valid evidence for the current Rev B2-J carrier.

The current Rev B2-J BOM is the authority for the carrier: W25Q16RVCNJM NOR, MB85RS64TPNF-G-AME2 FeRAM, TPS3828-33DBVR supervisor, two 1 kohm LED resistors, a 1 kohm WDI pull-down and seven 10 kohm pull-ups. Firmware starts the STM32L432KC at 4 MHz MSI; the 80 MHz figures elsewhere in this legacy document are not the current firmware operating point.

### 3.1 Boundary

The Rev B2-J board is a NUCLEO-L432KC carrier. Its 3.3 V rail load is only a subsystem budget. The complete-node 2 W requirement must include the NUCLEO board, ST-LINK/debug circuitry, onboard regulator losses, carrier and all attached loads, measured at the official external input. Do not claim full-node compliance from the 3.3 V carrier estimate.

### 3.2 Complete-node input envelope — conditional design pass

The demonstrator's bounded power configuration is **USB bus power through NUCLEO-L432KC CN1**, with the NUCLEO board's SB1 left OFF (the documented 300 mA USB profile), successful USB enumeration, the AegisMem carrier as the only attached shield, and no external loads on J7.

ST UM1956 Rev 6 §7.4.1 states that the NUCLEO-32 board plus its shield is limited to 300 mA after enumeration in this configuration. USB-IF's USB 2.0 VBUS ECN permits a maximum VBUS of 5.5 V. Using both upper bounds:

| Quantity | Bound |
|---|---:|
| USB input voltage maximum | 5.5 V |
| NUCLEO + carrier input current maximum | 300 mA |
| Complete-node input power upper envelope | **1.650 W** |
| Official design limit | 2.000 W |
| Remaining margin | **0.350 W (17.5% of limit)** |
| Limit utilization | 82.5% |

This is a **conditional design-envelope PASS**, not a measured power result. It bounds the complete NUCLEO + ST-LINK + carrier input at CN1 under the documented USB-powered configuration, so regulator losses and the carrier are inside the boundary. It does not rely on adding the carrier-only 0.1089 W subtotal to the Nucleo limit; that would double-count the carrier because UM1956's 300 mA limit explicitly includes the shield.

The envelope is invalid if the board is powered from VIN, external +5 V, external +3V3, a USB charger without enumeration, if SB1 is changed, if any additional load is attached, or if the NUCLEO power path is modified. UM1956 lists external +5 V input up to 500 mA and VIN input up to 800 mA; those modes do **not** independently prove the 2 W limit. The supported competition/demo configuration must therefore be stated as USB CN1 bus-powered, SB1 OFF, no additional external loads.

The current model emits design_envelope_status = PASS_CONDITIONAL, maximum_input_power_w = 1.65, and compliance_margin_w = 0.35. The 300 mA USB profile is the documented steady-state bus-current allocation after enumeration; it is not an oscilloscope-derived transient/inrush peak measurement. The physical complete-node status intentionally remains INCOMPLETE until measured average and peak input power are recorded for all four required modes. Do not describe the conditional interface-limit proof as physical measurement or product qualification.

### 3.3 Known-load subtotal (not total power)

At a conservative 3.6 V carrier rail:

| Load | Current used | Evidence |
|---|---:|---|
| STM32L432KC core baseline | 0.800 mA | 4 MHz, Range 2, 85 °C MAX, peripherals disabled |
| MB85RS64T | 0.100 mA | 1 MHz SCK MAX |
| W25Q16RV program/erase | 15.000 mA | Datasheet maximum for specified program/erase modes |
| TPS3828 WDI input | 0.190 mA | WDI input-current maximum |
| R2 WDI pull-down | 3.636 mA | 3.6 V / 990 ohm |
| Two LED paths | 7.273 mA | 2 x 3.6 V / 990 ohm; LED forward drop ignored |
| Seven pull-ups | 2.545 mA | 7 x 3.6 V / 9.9 kohm |
| **Known-load subtotal** | **29.545 mA** | **0.1064 W at 3.6 V** |

**0.1064 W is a partial known-load subtotal, not total board power and not a compliance pass.** The model still has unknown MCU peripheral overhead, NOR read current at the firmware's 1 MHz clock, TPS3828 supply current under driven-WDI conditions, carrier leakage, NUCLEO/ST-LINK current, regulator losses and any external loads.

The STM32 0.8 mA value is not total MCU current: the datasheet operating point has peripherals disabled, while this firmware enables SPI1, USART, SysTick and GPIO. The TPS3828 25 uA supply-current maximum is specified with WDI, MR and outputs unconnected and cannot be used as the board's driven-WDI current. The 1 kohm WDI resistor can draw 3.636 mA instantaneously at 3.6 V and -1% resistance. Its 50% healthy-loop duty is code-derived, not a measured worst-case average; a fault can leave the WDI line at one level until reset.

### 3.3 Measurement and release gate

Run the executable model:

```sh
python tools/engineering/power_budget.py --manifest hardware/power_budget_rev_b2j.json --out power_budget_rev_b2j.json
```

Record complete-node measurements using `hardware/power_measurement_template.json`. Required profiles are idle, nominal, recovery and worst-case. Record average and peak input current, input voltage, temperature, firmware/configuration, instrument, in-date calibration and measurement uncertainty. The tool applies uncertainty to measured power and refuses PASS unless all profiles are present at the complete-node input boundary.

```sh
python tools/engineering/power_budget.py --manifest hardware/power_measurement_template.json --out power_measurement_report.json --require-compliance
```

The empty template intentionally remains INCOMPLETE. Physical measurements are not available yet; do not invent them or claim the 2 W limit has been physically verified.

Power-interface references:
- ST UM1956 Rev 6, §7.4.1 and Table 4 (USB 300 mA profile including the shield): https://www.st.com/resource/en/user_manual/dm00231744-stm32-nucleo32-boards-mb1180-stmicroelectronics.pdf
- USB-IF USB 2.0 electrical ECN, VBUS maximum 5.5 V: https://www.usb.org/sites/default/files/USB20_32_BC12_Drop_Droop_1_4_1.pdf

Datasheets:
- ST STM32L432KC DS11451 Rev 4: https://www.st.com/resource/en/datasheet/stm32l432kc.pdf
- RAMXEED MB85RS64T DS501-00051-3v1-E: https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v1-E.pdf
- Winbond W25Q16RV Revision J: https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8919/W25Q16RV.pdf
- TI TPS382x SLVS165O Rev O: https://www.ti.com/lit/ds/symlink/tps3828.pdf

## 4. Physical Memory Geometry & Partition Map

### A. Internal MCU Flash (256 KB — STM32L432KC)
- `0x0800_0000 – 0x0800_7FFF` (**32 KB**): **Immutable Golden Core & Bootloader** (hardware write-protected via STM32 WRP option bytes; holds AegisMem recovery engine, SECDED/CRC32C routines, and emergency 20-byte telemetry beacon).
- `0x0800_8000 – 0x0803_FFFF` (**224 KB**): Active execution slots / staged task images.

### B. External SPI FRAM (8,192 Bytes — MB85RS64V)
- `0x0000 – 0x006F` (**112 B**): TMR Fault-Map Journal **Slot 0**
- `0x0100 – 0x016F` (**112 B**): TMR Fault-Map Journal **Slot 1**
- `0x0200 – 0x026F` (**112 B**): TMR Fault-Map Journal **Slot 2**
- `0x0300 – 0x1FFF` (**7,424 B**): Ring buffer for persistent fault event history & wear counters.

### C. External SPI NOR Flash (2,048 KB = 512 × 4-KB Sectors — W25Q16JV)
- Partitioned into 16+ logical task/spare banks (each holding SECDED-encoded 64-bit codewords + trailing CRC32C block integrity digest).

---

## 5. Timing Constraints & Watchdog Safety

- From the W25Q16JV datasheet, a 4-KB sector erase takes **45 ms typ / 400 ms max**, and a 256-B page program takes **0.4 ms typ / 3 ms max**.
- A single 1-block permanent fault recovery performs **2 sector erases** (1 stuck-at probe erase on the suspect block + 1 spare-block erase) plus page programs, read-back verification, and 3 FRAM commits, taking **~92.7 ms typ** (and **~810 ms worst-case** at `tSE max = 400 ms` × 2 + page programs). This remains safely below the **1.6 s (1,600 ms)** TPS3823 hardware watchdog timeout (`WDI`), and the firmware also toggles `WDI_PULSE` before each sector erase so multi-bad-spare retries never trigger a false watchdog reset.
- During multi-bad-spare retries, the firmware toggles `WDI_PULSE` between candidate block probes so legitimate recovery never triggers a false watchdog reset.

---

## 6. Software-Validated vs. Hardware-Pending Verification Matrix

| Verification Item | Status | Evidence / Method |
| :--- | :--- | :--- |
| Hamming(72,64) SECDED + CRC32C correctness | **Validated in Software** | 100% single-bit correction & double-bit detection tested in C99 + ASan/UBSan |
| TMR FRAM journal torn-write & 2-of-3 corruption survival | **Validated in Software** | 300 power-cut trials + 400 FRAM corruption trials via `libaegismem.so` |
| Cascading permanent fault survival vs. Watchdog & Dual-Bank | **Validated in Software** | 3,600 Monte Carlo runs across 1–12 permanent faults |
| Real SPI bus signal integrity @ 20 MHz & actual `tSE`/`tPP` variance | **Requires Physical Prototype** | Oscilloscope / logic analyzer capture on Nucleo-L432KC + breakout boards |
| Complete-node input power and transient peak (< 2 W verification) | **Requires Physical Prototype** | Calibrated shunt/current probe or power analyzer at CN1; capture idle, read, program, erase and recovery |
| Physical brownout / power-pull testing on FRAM & NOR rails | **Requires Physical Prototype** | Programmable PSU / MOSFET power-interruption test rig |
