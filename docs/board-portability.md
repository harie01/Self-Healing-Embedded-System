# Board portability and hardware requirements

## Compatibility statement

AegisMem is portable at the C99 recovery-engine and storage-interface layers. The current MCU-specific firmware is implemented for the STM32L432KC using a direct-register STM32L4 HAL. It is not a universal binary and is not verified on every development board.

| Platform | Status | Work required |
|---|---|---|
| STM32L432KC custom Rev A board | Target build exists; physical bring-up not performed | Assemble and complete the bring-up checklist |
| NUCLEO-L432KC | Closest candidate platform; not physically tested | Wire compatible SPI NOR and FRAM, map GPIO/CS/WDI/UART, compile and test the board adapter |
| Other STM32L4 boards | Not validated | Confirm MCU peripheral/register compatibility, pin map, clock tree, memory layout and watchdog wiring |
| STM32F0/F4/G0/G4/H7 and other STM32 families | Not validated | Implement and verify a family-specific MCU HAL and linker/startup configuration |
| RP2040 / Pico | Not validated | Implement SPI/GPIO/timebase/UART/watchdog adapters and linker/boot integration |
| ESP32 | Not validated | Implement an ESP-IDF adapter; account for RTOS scheduling, watchdog ownership and flash partitioning |
| AVR / classic Arduino boards | Not validated | Check SRAM/Flash capacity and implement an adapter; many boards are too constrained for the current configuration |
| Boards without external SPI NOR and persistent FRAM (or equivalent) | Unsupported by current hardware backend | Add a compatible backend and prove atomicity/endurance characteristics |

## Minimum hardware contract

A port must provide:

- C99 compiler and fixed-width integer types.
- SPI master with independent chip-select control.
- 3.3 V-compatible logic, or correctly level-shifted memory interfaces.
- Monotonic millisecond timebase and bounded peripheral waits.
- GPIO for reset/status and external supervisor WDI if used.
- UART or another diagnostic transport for bring-up.
- Watchdog service only after a complete healthy engine cycle.
- Non-volatile task storage with erase/program geometry matching its driver.
- Persistent journal storage with at least 768 bytes for the current six-slot format, plus migration space.
- A trusted recovery-data region independently verified before safe-mode use.

The current physical driver specifically assumes W25Q16JV-compatible 256-byte pages and 4-KiB erase sectors, plus MB85RS64V-compatible SPI FRAM. Another SPI memory is not interchangeable merely because it uses SPI.

## Porting boundaries

1. C99 core: recovery policy, ECC, CRC, journal codec and storage-operation contract. No MCU registers belong here.
2. Storage backend: implement block read/erase/write and journal read/write for the selected media.
3. MCU HAL: implement SPI, chip select, monotonic time, bounded waits, GPIO, UART and watchdog.
4. Board profile: pin assignments, clocks, linker regions and memory geometry.
5. Validation: host tests, target cross-build, peripheral-driver tests, then hardware-in-the-loop tests.

Do not advertise a platform as supported until the target build and board-specific tests pass. Physical support additionally requires measured bring-up and fault-injection evidence.

## Current Rev A resource profile

- MCU target: STM32L432KC family, Cortex-M4.
- External NOR: 2 MiB device; current prototype maps 16 x 4-KiB sectors (64 KiB) to 16 logical blocks. Remaining NOR capacity is unallocated.
- Logical block payload: 256 bytes; ECC and CRC metadata add 36 bytes per record.
- FRAM: 8 KiB total; six 128-byte journal slots consume 768 bytes (9.375%).
- Golden Core: 16-KiB linker-reserved MCU Flash window; current image is only an 80-byte integrity anchor, not an executable recovery bootloader.
- Static target stack reservation: 8 KiB. Analysis is in docs/audit/stack-safety-analysis.md.

The one-sector-per-logical-block mapping favours isolation and simple erase semantics over density. It is a small demonstrator layout, not an efficient general-purpose flash translation layer. Packing multiple logical records into a sector would require a sector-level copy-on-write allocator and a new power-cut test matrix; do not change this layout casually.
