# Target Timing Budget and Watchdog Margin

## Current firmware clock profile

The latest B2-J firmware profile runs the STM32L432KC from the 4 MHz MSI reset clock and configures SPI1 for 2 MHz (PCLK/2). PB3/PB4/PB5 use GPIO low-speed mode (OSPEEDR=00) to avoid unnecessarily fast edges on the shared NOR/FRAM bus. These are source-code settings; SCK and GPIO edge timing still require oscilloscope/logic-analyser confirmation on the assembled NUCLEO/carrier.

| Parameter | Current profile | Evidence / status |
|---|---:|---|
| MCU SYSCLK | 4 MHz | Firmware clock configuration; measure on target |
| SPI1 SCK | 2 MHz | BOARD_SPI1_SCK_HZ=2000000U, BR=000; measure SCK |
| SPI GPIO speed | Low (00) | PB3/PB4/PB5 OSPEEDR cleared in NUCLEO; PA5/PA6/PA7 in legacy Rev A |
| STM32 low-speed I/O capability | 5 MHz max at 50 pF; 25 ns max Tr/Tf at 50 pF | ST DS11451 Rev 4, Table 59 |
| MB85RS64T rated SPI maximum | 10 MHz | RAMXEED datasheet |
| W25Q16RV rated SPI maximum | 133 MHz | Winbond W25Q16RV Rev J |
| TPS3828-33 VDD hysteresis | 30 mV | TI TPS382x Rev O; modelled for reset recovery |
| TPS3828 watchdog timeout | 0.9 s min / 1.6 s typ / 2.5 s max | TI TPS382x Rev O |
| STM32L432 IWDG timeout | 400 ms nominal; 376-434 ms across 34-29.5 kHz LSI limits | PR=/256, RLR=49; ST DS11451 Rev 4 Table 48; target register implementation, not yet bench-measured |
| ADC internal monitor | VREFINT channel 0 and temperature sensor channel 17; 640.5-cycle sample time at 4 MHz (about 163 us per conversion including 12.5-cycle conversion) | RM0394 Rev 5 ADC1 channel map/CCR; calculated, not measured |
| TPS3828 reset delay | 120 ms min / 200 ms typ / 300 ms max | TI TPS382x Rev O |
| Main-loop delay | 250 ms | Firmware source |
| NOR page-program internal time | 0.25 ms typ / 2 ms max | W25Q16RV Rev J |
| NOR 4 KiB sector-erase internal time | 30 ms typ / 240 ms max | W25Q16RV Rev J |
| FRAM operating current envelope | 0.8 mA max at 10 MHz | RAMXEED MB85RS64T datasheet; conservatively used as an upper envelope at 2 MHz |

## Transfer-time estimates at 2 MHz

SPI wire time is approximately bytes × 8 / clock frequency:

- A raw 292-byte logical record payload alone requires 1.168 ms at 2 MHz, before command headers, WREN, WEL/status reads, polling, GPIO/CS overhead or internal program time.
- A 292-byte logical NOR record spans two 256-byte pages, but the physical adapter issues three page-program commands: 256-byte payload, 32-byte ECC, then the final 4-byte CRC commit. Three WREN commands and three 4-byte command/address headers add 15 wire bytes. Three WEL reads and three minimum post-program BUSY reads add at least 12 further bytes. The lower-bound transfer is therefore 319 bytes, or 1.276 ms at 2 MHz before polling-loop repeats and GPIO/CS overhead. Add three internal page-program times: 0.75 ms typical / 6 ms maximum, giving a lower-bound total near 2.026 ms typical / 7.276 ms maximum.
- Journal v3 uses 192-byte records. Each physical journal write is read back by the adapter: WREN (1 byte) + WRITE header/address (3 bytes) + 192-byte payload + READ header/address (3 bytes) + 192-byte readback = 391 bytes, or about 1.564 ms at 2 MHz before GPIO/CS and software overhead. A 3-replica commit is therefore at least 4.692 ms. A normal relocation has at least three journal commits (quarantine, erase intent, new mapping), about 14.076 ms of FRAM wire time; shedding adds another commit.

These are lower-bound estimates, not measured driver durations. They exclude variable BUSY polling, task scheduling, UART output, retries, flash internal operation variation and physical bus loading. The NOR erase maximum remains 240 ms per 4 KiB sector.

## GPIO edge-rate rationale

The B2-J NUCLEO profile configures PB3/PB4/PB5 at low GPIO speed (OSPEEDR=00) for the 2 MHz SPI1 bus; the legacy Rev-A profile configures PA5/PA6/PA7 at the same low speed. ST DS11451 Rev 4 Table 59 specifies up to 5 MHz at 50 pF and up to 25 ns rise/fall at 50 pF for low-speed mode. This comfortably exceeds the 2 MHz clock requirement and reduces unnecessary edge rate. The SPICE edge model uses 25 ns edges, 6 pF per memory input, 3 pF assumed trace capacitance, and swept driver/trace parasitics.

This is a design choice supported by datasheet limits and a first-order model; it is not a measured signal-integrity result. Probe SCK/MOSI at both memory pins on the assembled board and verify ringing, VIH/VIL margin and setup/hold time.

## Watchdog acceptance rule

The external TPS3828 watchdog's minimum timeout is 0.9 s, not 1.6 s. Firmware must be safe at the minimum bound. The STM32L432 IWDG is configured independently for 400 ms nominal using LSI/256 and reload 49. ST specifies LSI from 29.5 to 34 kHz over the full voltage/temperature range, which bounds this nominal setting to approximately 376?434 ms. WDI and IWDG are refreshed only by the health-approved watchdog kick; low-level polling loops do not service either watchdog. This is a calculated configuration bound, not a measured board result. The target also samples ADC1 VREFINT on channel 0 and the internal temperature sensor on channel 17, enabling VREFEN and CH17SEL and using 640.5 ADC-clock sample cycles. At the 4 MHz HCLK this is about 163 us per conversion. VDD/temperature conversion still uses nominal sensor constants in env_monitor.c; factory-calibrated TS_CAL/VREFINT_CAL scaling and physical accuracy validation remain outstanding.

A valid target timing result must include the complete worst-case successful health cycle, including storage reads, quarantine/erase-intent/mapping journal commits, all NOR writes/erases, ECC/CRC work, UART output, retries and the 250 ms loop delay. A single 240 ms erase does not define the entire cycle.

Measure worst-case cycle duration on hardware and retain explicit margin against 0.9 s. If legitimate recovery can exceed the minimum timeout, redesign the recovery scheduling or supervisor strategy; do not hide the issue by kicking WDI from a low-level busy loop.

## Outstanding measurements

- Actual MSI frequency and SPI SCK frequency on the NUCLEO.
- NOR exact orderable suffix, JEDEC ID and actual tPP/tSE behavior.
- FRAM RDID and 192-byte journal write/readback duration.
- Maximum complete health-cycle duration under healthy, degraded and recovery workloads.
- TPS3828 RESET assertion/release timing and reset-line rise time.
- SPI edge/ringing/overshoot at both memory pins.
- Watchdog timeout margin over voltage and temperature.

The firmware driver retains 20 ms page-program and 600 ms sector-erase software timeouts. These are conservative timeout ceilings, not expected operation times or guarantees of completion. The present supervisor, FeRAM and NOR combination has an operating-temperature intersection no wider than -40°C to +85°C because the TPS3828 and MB85RS64T are rated to +85°C. Until the measurements above exist, target timing and watchdog-margin claims remain estimates.

## Runtime timing instrumentation

The NUCLEO firmware now enables the Cortex-M4 DWT cycle counter when the implementation is present. At boot it reports cumulative startup cycles and the TPS3828 minimum-window reference in core cycles. During runtime it reports the maximum observed engine-tick cycle count and the maximum complete health-loop interval in microseconds.

- MAX ENGINE TICK CYCLES measures the bounded engine step using DWT CYCCNT. At the current 4 MHz MSI clock, convert cycles to time using cycles / 4 microseconds.
- MAX COMPLETE HEALTH CYCLE US uses the SysTick-derived monotonic microsecond clock and includes the engine step, diagnostics/telemetry, watchdog decision, 250 ms WFI delay and stack-watermark sampling. It is the relevant software interval for evaluating successive health-approved WDI opportunities.
- BOOT CYCLES CUMULATIVE spans board initialization through memory identification and engine boot/provisioning. Storage progress callbacks may service WDI during this interval, so this cumulative number is not a single watchdog interval.
- TPS3828 MIN WINDOW CYCLES is SYSCLK × 900 ms; at 4 MHz it is 3,600,000 cycles. It is a reference bound, not proof of watchdog margin.

DWT elapsed-cycle arithmetic uses unsigned 32-bit subtraction and is valid for each measured interval shorter than one counter wrap. At 4 MHz the DWT counter wraps after about 1,073.7 seconds. The complete-loop duration uses the 64-bit SysTick-derived microsecond clock, so it includes WFI sleep time that the DWT cycle counter may not count.

This is instrumentation, not a physical timing result. Flash the runtime image, capture UART output under healthy, degraded, relocation, maximum-erase and retry workloads, and retain the maximum complete-loop interval alongside logic-analyser traces of WDI. Do not close P0-3, P1-10, P1-11 or P3-8 on the basis of static analysis or the presence of counters alone.
