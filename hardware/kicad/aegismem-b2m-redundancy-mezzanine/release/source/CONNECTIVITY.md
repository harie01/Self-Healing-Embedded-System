# B2-M mezzanine connectivity

## J1 ? SPI1 (bottom-side female socket)

| Pin | Net | Destination |
|---:|---|---|
| 1 | SPI1_SCK | Carrier J8.1 / PA5 |
| 2 | GND | Carrier J8.2 |
| 3 | SPI1_MISO | Carrier J8.3 / PA6 |
| 4 | SPI1_MOSI | Carrier J8.4 / PA7 |

## J2 ? I2C1, R1 CS and power (bottom-side female socket)

| Pin | Net | Destination |
|---:|---|---|
| 1 | +3V3 | Carrier J7.1 |
| 2 | GND | Carrier J7.2 |
| 3 | I2C1_SCL | Carrier J7.3 / PB6 |
| 4 | I2C1_SDA | Carrier J7.4 / PB7 |
| 5 | FRAM1_CS_MCU | Carrier J7.5 / PA8 |

## U1 ? MB85RS64TPNF-G-AME2 (R1, SPI)

| Pin | Net |
|---:|---|
| 1 | FRAM1_CS_MCU |
| 2 | SPI1_MISO |
| 3 | FRAM1_WP_N |
| 4 | GND |
| 5 | SPI1_MOSI |
| 6 | SPI1_SCK |
| 7 | FRAM1_HOLD_N |
| 8 | +3V3 |

R3 pulls CS# high; R4 and R5 pull WP# and HOLD# high. All are 10 kOhm.

## U2 ? MB85RC64TA (R2, I2C)

| Pin | Net |
|---:|---|
| 1 | GND (A0) |
| 2 | GND (A1) |
| 3 | GND (A2) |
| 4 | GND |
| 5 | I2C1_SDA |
| 6 | I2C1_SCL |
| 7 | GND (WP low) |
| 8 | +3V3 |

A0/A1/A2 low selects 7-bit address 0x50. R1/R2 are 4.7 kOhm pull-ups on SCL/SDA. C1/C2 are 100 nF local bypass capacitors.

## Probe points

| Ref | Label | Net |
|---|---|---|
| TP1 | SCK | SPI1_SCK |
| TP2 | MISO | SPI1_MISO |
| TP3 | MOSI | SPI1_MOSI |
| TP4 | SCL | I2C1_SCL |
| TP5 | SDA | I2C1_SDA |
| TP6 | CS# | FRAM1_CS_MCU |

The 8-byte region 0x1F00..0x1F07 in R2 is reserved for a reversible I2C read/write/restore startup diagnostic. It is not journal or wear metadata and must remain reserved.
