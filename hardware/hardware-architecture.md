# AegisMem — Physical Hardware Architecture & Datasheet-Backed Design

**Track:** EC-02 — Self-Healing Embedded Systems When Memory Hardware Fails Permanently  
**Team:** The Maniacs | Panimalar Engineering College, ECE  
**Design Power Constraint:** $\le 2.0\text{ W}$ (EC-02 Official Requirement)

---

## 1. Component Selection (Verified COTS Datasheets)

Every component below is a commercially available (COTS) industrial-grade semiconductor selected specifically to eliminate single points of failure while staying orders of magnitude below the **2 W** power ceiling.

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

## 3. Datasheet Power Budget Analysis (Proving $\ll 2.0\text{ W}$)

> **Note:** The values below are **calculated from official manufacturer datasheets** at $V_{DD} = 3.3\text{ V}$. Physical bench current measurements will be recorded once the PCB/breadboard prototype is assembled.

| Component | Active Mode Current (Datasheet) | Active Power @ 3.3 V | Sleep / Idle Power @ 3.3 V | Peak Worst-Case Power @ 3.3 V |
| :--- | :--- | :---: | :---: | :---: |
| STM32L432KC @ 80 MHz | 6.72 mA (84 µA/MHz) | 22.2 mW | 0.003 mW (Stop 2) | 33.0 mW |
| MB85RS64V SPI FRAM @ 20 MHz | 1.5 mA typ (active write) | 5.0 mW | 0.033 mW (10 µA) | 9.9 mW |
| W25Q16JV SPI NOR Flash (Erase/Prog) | 20 mA typ / 25 mA max | 66.0 mW | 0.016 mW (5 µA PD) | 82.5 mW |
| TPS3823 Supervisor | 0.025 mA typ | 0.08 mW | 0.08 mW | 0.13 mW |
| Telemetry UART / Low-Duty Link | ~15 mA typ (UART/USB) | 49.5 mW | 1.0 mW | 150.0 mW (TX burst) |
| **Total Node Power** | — | **~142.8 mW (0.143 W)** | **~1.13 mW** | **~275.5 mW (0.276 W)** |

**Margin vs. EC-02 Constraint (2.0 W):** Even during simultaneous NOR sector erase + MCU 80 MHz execution + telemetry burst, calculated peak power is **~0.276 W** — providing a **> 7× safety margin** below the 2.0 W limit.

---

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
| Actual power draw under active erase + RF TX (< 2 W verification) | **Requires Physical Prototype** | INA219 / USB power meter bench measurement |
| Physical brownout / power-pull testing on FRAM & NOR rails | **Requires Physical Prototype** | Programmable PSU / MOSFET power-interruption test rig |
