> **Superseded by Rev B2-J (2026-12-30):** This B2i document describes the earlier PA5/PA6/PA7 SPI routing and SB16/SB18-off assembly constraint. Do not use it for the current B2-J carrier. The current design routes SPI1 on PB3/PB4/PB5; see docs/nucleo-l432kc-prototype.md and hardware/kicad/aegismem-nucleo-carrier-rev-b2j/README.md.

> **M3 evidence update (2026-12-30):** Any earlier 4,800-trial M3 percentages in this report are superseded. The current-source campaign drains RECOVERY_PENDING, validates AegisMem through its ECC/CRC application read API, and reports raw-media cleanliness separately. See docs/final-benchmark-summary.md and results/m3_after_transaction_drain/.

# AegisMem — Final Verification Report (Rev B2-I)

**Date:** 2026-12-28  
**Repository:** Self-Healing-Embedded-System  
**Branch:** challenge  
**Expected HEAD:** bd2b4393c2cb5402609cff39f4bcc4c858cde7e722fd85ff5bf9aa8ebc00e403  
**Disposition:** CAD-verified carrier and software-verified prototype; physical HIL not performed.

## Executive result

**12/13 engineering stages complete.** Rev B2-I closes the native schematic and routing work. The remaining stage is physical validation and final review of KiCad checks that remain disabled by project defaults.

## Latest CAD results

| Check | Result |
|---|---|
| Native schematic | Generated and opens through KiCad CLI ERC |
| Schematic ERC | **0 errors, 0 warnings** |
| PCB DRC | **0 violations** |
| Unconnected pads | **0** |
| Footprint errors | **0** |
| Schematic/PCB parity | **0 issues** |
| Minimum trace width | 0.15 mm |
| Minimum clearance | 0.20 mm |
| PCB | 2-layer, 62 × 48 mm, 31 footprints |

The report still lists 4 ERC and 5 DRC check categories as ignored. They are not silently described as passing. Review them in KiCad before fabrication sign-off.

## Electrical mapping

| Function | MCU | NUCLEO header |
|---|---|---|
| SPI SCK | PA5 | CN4-8 |
| SPI MISO | PA6 | CN4-7 |
| SPI MOSI | PA7 | CN4-6 |
| NOR CS# | PA4 | CN4-9 |
| FRAM CS# | PB0 | CN3-6 |
| Watchdog WDI | PB1 | CN3-9 |
| I2C SCL spare | PB6 | CN3-8 |
| I2C SDA spare | PB7 | CN3-7 |
| Auxiliary CS# | PA8 | CN3-12 |
| +3V3 | — | CN4-14 |
| GND | — | CN3-4 / CN4-2 |
| NRST | — | CN3-3 / CN4-3 |

**Assembly constraint:** SB16 and SB18 must be checked and set OFF for this carrier configuration so the NUCLEO I2C routing does not bridge the PA5/PA6 SPI nets to PB6/PB7. Confirm the actual board revision and bridge state before fitting the carrier.

## BOM correction

- NOR: **W25Q16RVCNJM**, 16-Mbit, 2.7–3.6 V, 150-mil SOP-8, industrial-plus temperature grade. The part is listed active but with a long lead time and no manufacturer longevity commitment. It replaces the discontinued W25Q16JV selection.
- FRAM: **MB85RS64TPNF-G-AME2**, 64-Kbit SPI FeRAM, bare SOP-8 IC; not a six-pin module.
- Supervisor: **TPS3828-33DBVR**, SOT-23-5, open-drain RESET# and watchdog input.
- Firmware's NOR JEDEC check is EF 70 15 for the selected W25Q16RV-M MPN W25Q16RVCNJM, as specified by the W25Q16RV_DTR datasheet.

## Existing software evidence retained

- C99 fail-closed core: 29/29 tests.
- Memory-layout/power-cut host model: 4/4 tests.
- Python tests: 51/51.
- A/B boot metadata/profile tests: 4/4.
- ARM target build: 15/15 steps.
- Static stack review: 3,524 B reviewed worst-case path within 8,192 B reserved stack.
- M3 campaign: 4,800 paired simulated trials; 48 groups; zero silent corruption in the corrected current-source campaign; no application Golden fallback state exists.
- Previous host/KiCad aggregate: 13/13.

These results do not substitute for physical testing. The A/B module is not a reset-stage executable bootloader.

## Physical validation not performed

No NUCLEO-L432KC, assembled carrier, NOR, FRAM or TPS3828 was physically connected or measured. There are no real measurements for supply current, SPI signal integrity, supervisor timing, watchdog reset timing, power-cut recovery, fault injection or runtime stack watermark.

## Repository safety

No commit, push, reset, clean, deletion, deployment or GitHub Actions trigger was performed. Existing work was preserved.
