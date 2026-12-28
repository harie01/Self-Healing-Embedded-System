# AegisMem — Connector Pinout, Test-Point Map & Expansion Specification

**Logic level:** **3.3 V CMOS only** across all headers and test points. Never apply 5 V to any signal or power pin on Rev A.

---

## 1. Rev A Prototype Connectors (`hardware/kicad/aegismem-rev-a/`)

| Ref | Function | Pin | Net | Notes |
| :--- | :--- | :-: | :--- | :--- |
| **`J1`** | SWD Debug (1×5, 2.54 mm) | 1 | `+3V3` | Target reference voltage (do not back-power > 3.6 V) |
| | | 2 | `SWDIO` | `U1` pin 23 (`PA13`) |
| | | 3 | `SWCLK` | `U1` pin 24 (`PA14`) |
| | | 4 | `RESET_N` | `U1` pin 4 (`NRST`) / `U4` `RESET#` |
| | | 5 | `GND` | Ground return |
| **`J2`** | UART Console (1×4, 2.54 mm) | 1 | `+3V3` | Leave NC if board powered from `J3` |
| | | 2 | `GND` | Ground return |
| | | 3 | `UART_TX` | `U1` pin 19 (`PA9`, USART1_TX) → adapter RX |
| | | 4 | `UART_RX` | `U1` pin 20 (`PA10`, USART1_RX) ← adapter TX |
| **`J3`** | Regulated Power Input (1×2) | 1 | `VIN_3V3` | **Regulated 3.3 V only**; feeds `R14` 0.1 Ω shunt |
| | | 2 | `GND` | Power return (no reverse-polarity protection!) |
| **`J4`** | NOR CS Fault-Injection Link | 1–2 | `NOR_CS_MCU` ↔ `NOR_CS_N` | Remove jumper to isolate `U2` (W25Q16JV) |
| **`J5`** | FRAM CS Fault-Injection Link | 1–2 | `FRAM_CS_MCU` ↔ `FRAM_CS_N` | Remove jumper to isolate `U3` (MB85RS64V/T) |

## 2. Rev A Test Points (`TP1`–`TP9`)

| TP | Net | Measurement Purpose |
| :-: | :--- | :--- |
| `TP1` | `VIN_3V3` | High side of `R14` (0.1 Ω shunt) |
| `TP2` | `+3V3` | Low side of `R14`; `I_mA = (V_TP1 - V_TP2)_mV × 10` |
| `TP3` | `GND` | Ground reference clip point |
| `TP4` | `RESET_N` | Supervisor/MCU reset waveform |
| `TP5` | `SPI_SCK` | Shared SPI1 clock (1 MHz default) |
| `TP6` | `SPI_MOSI` | Shared SPI1 MOSI |
| `TP7` | `SPI_MISO` | Shared SPI1 MISO |
| `TP8` | `NOR_CS_N` | W25Q16JV chip-select (active low) |
| `TP9` | `FRAM_CS_N` | MB85RS64V/T chip-select (active low) |

---

## 3. Primary NUCLEO-L432KC Prototype Wiring

| Signal | Nucleo Pin | Target Device | Notes |
| :--- | :--- | :--- | :--- |
| `SPI1_SCK` | `PA5` | NOR & FRAM `SCK` | Shared bus, Mode 0, 1 MHz bring-up |
| `SPI1_MISO` | `PA6` | NOR & FRAM `SO` | Shared bus |
| `SPI1_MOSI` | `PA7` | NOR & FRAM `SI` | Shared bus |
| `NOR_CS#` | `PA4` | W25Q16JV `CS#` | 10 kΩ pull-up recommended |
| `FRAM_CS#` | `PB0` | MB85RS64T `CS#` | Active lifecycle (`MB85RS64TPNF-G-AME2`) |
| `WDI` | `PB1` | TPS3828-33 pin 4 | 1 kΩ pull-down if monitoring active through reset |
| `NRST` | `NRST` | TPS3828-33 pin 1 | **Open-drain** `RESET#` + 10 kΩ pull-up to 3.3 V |
| `UART VCP` | `PA2` / `PA15` | Onboard ST-LINK VCP | No external USB-UART adapter needed |

---

## 4. Reserved Expansion Interfaces (For Carrier / Rev B)

| Interface | Pins | Voltage / Limits | Intended Use |
| :--- | :--- | :--- | :--- |
| **Expansion I²C** | `PB6` (`SCL`), `PB7` (`SDA`), `3V3`, `GND` | 3.3 V, 100/400 kHz, external 4.7 kΩ pull-ups | INA219/INA226 current monitor or external TMP117 temp sensor |
| **Auxiliary SPI CS** | `PA8` (`CS_AUX#`) + shared `SPI1` | 3.3 V, max 10 MHz (FRAM-limited) | Alternate memory variants (e.g., MRAM/EEPROM comparison) |
| **Fault-Injection Header** | `GND`, `NOR_CS_MCU`, `NOR_CS_N`, `FRAM_CS_MCU`, `FRAM_CS_N`, `NRST` | 3.3 V logic | Automated relay/FET HIL harness for repeatable fault injection |
