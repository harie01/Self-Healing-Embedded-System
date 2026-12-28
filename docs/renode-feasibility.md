# Renode Simulation Feasibility Assessment (S-04)

**Status:** Feasibility documented; local Renode binary is **not installed** in this environment (`renode : NOT FOUND`).

## 1. Target Hardware vs. Renode Support Matrix

| Component | Part | Renode Support | Gaps / Notes |
|---|---|---|---|
| MCU | STM32L432KCU6 (Cortex-M4F, 256 KB Flash, 64 KB SRAM) | Partial (STM32L4 family models exist; custom `.repl` needed for L432 memory map & USART1/SPI1 base addresses) | Internal ADC temperature sensor & VREFINT calibration require stubbing |
| SPI NOR Flash | W25Q16JV (16 Mbit / 2 MiB) | Good (`SPI.Micron_MT25Q` / generic SPI flash model can be adapted for page/sector commands) | Must verify JEDEC ID override (`0xEF 0x40 0x15`) and `tSE` busy latency |
| SPI FRAM | MB85RS64V (64 Kbit / 8 KiB) | Not built-in by name | Requires a small custom Python/C# peripheral script modeling `RDID`/`READ`/`WRITE`/`WREN` over 8 KiB |
| Supervisor | TPS3823-33DBVR (1.6 s WDI) | Not built-in | Modeled via GPIO toggle watcher on `PB1` triggering simulated MCU reset if no edge within 1,600 ms |

## 2. Prerequisites to Run Renode Locally

1. Install `arm-none-eabi-gcc` and build the firmware ELF via CMake:
   ```powershell
   cmake -S firmware -B firmware/build-arm -DCMAKE_TOOLCHAIN_FILE=firmware/cmake/arm-none-eabi.cmake
   cmake --build firmware/build-arm
   ```
2. Install Renode (>= 1.15) and verify `renode --version`.
3. Add a custom `sim/renode/aegismem_stm32l432.repl` and `sim/renode/run_aegismem.resc` matching the memory map in `firmware/linker/STM32L432KCUX_FLASH.ld` (`FLASH @ 0x08000000`, `GOLDEN_CORE @ 0x0803C000`, `RAM @ 0x20000000`).

## 3. Evidence Boundary

No Renode execution results are claimed in this repository revision. Until `arm-none-eabi-gcc` and Renode are installed, firmware drivers are verified via host-compiled mock SPI tests (`firmware/tests/test_firmware_drivers.c`).
