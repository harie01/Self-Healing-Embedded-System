> **Historical baseline:** The PA5/PA6/PA7 mapping below describes the earlier Rev-A/B2i design. Rev B2-J supersedes it with PB3/PB4/PB5 SPI1 routing; do not treat this baseline pin list as the current NUCLEO carrier mapping.

﻿# AegisMem Independent Engineering Baseline

Audit state: NOT READY
Branch: challenge
Baseline commit: 418ef8e
Working tree: Antigravity changes remain uncommitted alongside earlier user changes. This document is additive. Do not reset or clean the tree.

## 1. Executive decision

The repository is a host-tested prototype plus an incomplete STM32 target scaffold. It is not a functioning self-healing embedded system.

The central architectural defect is confirmed in source: firmware/src/main.c initializes the physical W25Q16JV/MB85RS64V drivers and aegis_phys_hal_t, but never calls aegis_engine_init, aegis_engine_cold_boot, aegis_engine_boot_recover or aegis_engine_tick. The current engine API embeds aegis_sim_hal_t, and the engine implementation directly uses aegis_hal_* simulation operations. Therefore, simply calling the engine from main would still operate on the simulation backend. A backend-neutral storage interface is required.

## 2. Confirmed defects

| Priority | Finding | Evidence | Required correction |
|---|---|---|---|
| Critical | Physical recovery is not connected to target | firmware/src/main.c; c_core/include/aegismem_engine.h; engine calls aegis_hal_* | Introduce backend-neutral storage ops and adapt simulator and physical devices. |
| Critical | SysTick is not started | system_stm32l432.c defines SysTick_Handler and reads s_tick_ms, but board init does not program SysTick CTRL/LOAD/VAL | Configure from confirmed core clock before any delay/timeout; prove tick increments. |
| Critical | SPI waits are unbounded | hw_spi_transfer loops on TXE/RXNE/BSY without deadlines | Add bounded timeouts and guarantee CS deassertion on all exits. |
| Critical | NOR busy wait can feed watchdog forever | w25q16_wait_ready calls watchdog callback on every busy poll | Remove watchdog servicing from driver wait loops. |
| Critical | Target build configuration is incomplete | CMake uses -nostdlib; target omits engine, journal and physical-layout sources | Define freestanding C runtime strategy and link all required target sources. |
| High | Startup vector table has wrong element type | startup_stm32l432kc.c casts initial stack address to a function pointer | Use a correctly laid out vector representation; verify ELF vector table. |
| High | Golden Core region is empty | Linker reserves .golden_core but no object is linked into it | Add real immutable image object, bounds checks and boot CRC verification. |
| High | Golden reference is writable SRAM | aegis_engine_t stores golden_ref_image and task refs in RAM | Define factory provisioning and immutable-reference strategy. |
| High | NOR write relies on caller erase order | aegis_phys_hal_write_block programs 256 B + 36 B without erasing | Implement copy-on-write transaction to spare sector; commit only after readback verification. |
| High | FRAM stores raw C struct | aegis_phys_hal_fram_read/write cast aegis_fault_map_t to bytes | Use explicit versioned fixed-endian serialization, length, sequence, CRC and commit marker. |
| High | WDI may be driven static during startup | PB1 configured as output early; setup may block | Keep WDI high impedance during early boot; begin explicit edge servicing only after health loop starts. |
| High | Telemetry contains fabricated values | main.c seeds 3300 mV and 0 C before unsupported ADC result | Emit invalid/NA measurements, never fabricated fallbacks. |
| High | RECOVERED LED asserted on healthy boot | Active-low output is asserted when both memory ID probes pass | Keep it off until a recovery operation completes and is verified. |
| High | NOR BOM suffix is ambiguous | BOM says W25Q16JVSS; driver accepts only EF 40 15 | Select exact orderable suffix and datasheet revision; validate approved JEDEC ID. |
| Medium | Tests can hide failures | assert may disappear with NDEBUG; summary count is hard-coded | Use always-active test macros and computed totals. |
| Medium | NOR mock omits WEL clear behavior | Mock does not clear write-enable latch after program | Model WEL lifecycle, protection, errors, timeout and power loss. |
| Medium | IWDG not implemented | Watchdog header says dual manager; board callbacks are NULL | Implement internal IWDG or document external-only watchdog accurately. |

## 3. Verified board and memory facts

- MCU BOM: STM32L432KCU6, UFQFPN32.
- Board pin map: PA0 fault LED, PA1 recovered LED, PA4 NOR CS, PA5/PA6/PA7 SPI1, PB0 FRAM CS, PB1 WDI, PA9/PA10 USART1, PA13/PA14 SWD, PH3/BOOT0 pin 31, NRST pin 4.
- ST UFQFPN32 pinout confirms these package pin numbers.
- Logical record size is 292 bytes: 256-byte payload + 32-byte ECC + 4-byte CRC. It cannot be sent as one W25Q page program.
- Physical layout currently assigns one 4-KiB NOR sector per logical block; block 0 is software guarded as golden data.
- STM32L432KC family supports up to 256 KiB Flash and 64 KiB SRAM. Linker arithmetic of 240 KiB application + 16 KiB reserved is correct, but actual target density, placement, protection and RAM budget still require ELF/map verification.
- R14 is a 0.1-ohm shunt with test points only. There is no current-sense amplifier or MCU differential ADC path. MCU current telemetry must be NA on Rev A.
- No external temperature sensor exists. Internal MCU temperature is die temperature, not ambient/PCB temperature, and requires calibrated ADC/VREF handling.

## 4. Required architecture

Refactor the engine to depend on a backend-neutral storage operations table, not aegis_sim_hal_t.

Minimum operations:
- read_block(context, block_id, words, crc)
- erase_block(context, block_id)
- write_block(context, block_id, words, crc)
- journal_read(context, slot, serialized_record)
- journal_write(context, slot, serialized_record)

Rules:
1. Keep the simulator backend for deterministic host tests.
2. Add a physical backend over W25Q16JV and MB85RS64V.
3. Do not embed simulator backing arrays/fault masks in target engine state.
4. Preserve typed distinctions among timeout, bus error, CRC failure, write failure, power loss and invalid address.
5. Watchdog servicing is owned by a health supervisor, not the storage backend or polling loops.
6. FRAM is an 8-KiB journal/metadata device, not a mirror of the 2-MiB NOR.

## 5. Release gates

G0 architecture: backend-neutral engine and versioned media format reviewed.
G1 build: strict ARM compile/link, vector table and linker map verified.
G2 host: simulator and driver mocks pass deterministic tests including power-cut permutations.
G3 target bring-up: SWD flash, reset, clock, SysTick, UART and GPIO verified on hardware.
G4 memory: device IDs, read/write/erase/verify, WEL and timeout behavior verified physically.
G5 recovery: engine runs through physical backend; failed operation succeeds after recovery.
G6 HIL: watchdog, reset, fault isolation, power interruption and telemetry evidence captured.
G7 manufacturing: exact MPN/BOM, fab capability and release package approved.

This baseline does not claim a fresh ARM build, physical test, Renode simulation or complete datasheet sign-off.
