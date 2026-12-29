# Target Timing Budget and Watchdog Margin

## Current firmware clock profile

The current STM32 startup code deliberately remains at the 4 MHz MSI reset clock. It does not configure the MCU for its 80 MHz maximum. SPI1 is configured for an initial 1 MHz bus. Simulation estimates must use the configured clocks, not the MCU's headline maximum ratings.

| Parameter | Current profile | Evidence / status |
|---|---:|---|
| MCU SYSCLK | 4 MHz | Firmware register configuration; verify with MCO or timer capture on hardware |
| SPI1 | 1 MHz | Firmware prescaler configuration; verify SCK on hardware |
| MB85RS64T rated SPI maximum | 10 MHz | RAMXEED datasheet; the prototype uses a lower initial clock |
| TPS3828 watchdog timeout | 1.6 s nominal | TI product/datasheet value; physical timing and tolerance still to be measured |
| Main-loop delay | 250 ms | Firmware source |
| NOR page-program internal time | 0.25 ms typical / 2 ms max per page | W25Q16RV Rev J datasheet; confirm exact lot/MPN applicability |
| NOR 4 KiB sector-erase internal time | 30 ms typical / 240 ms max | W25Q16RV Rev J datasheet; confirm exact lot/MPN applicability |

## Transfer-time estimates at 1 MHz

SPI transfer time is approximately bytes x 8 / clock frequency:
- A raw 292-byte logical record payload alone requires 2.336 ms at 1 MHz, before command headers, WREN, WEL/status reads, polling, GPIO/CS overhead or internal program time.
- A 292-byte logical NOR record spans two 256-byte pages, but the physical adapter issues three page-program commands: 256-byte payload, 32-byte ECC, then the final 4-byte CRC commit. Three WREN commands and three 4-byte command/address headers add 15 wire bytes. Three WEL reads and three minimum post-program BUSY reads add at least 12 further bytes. The lower-bound transfer is therefore about 2.552 ms at 1 MHz before polling-loop repeats and GPIO/CS overhead. Add three internal page-program times: 0.75 ms typical / 6 ms maximum, giving a lower-bound total near 3.30 ms typical / 8.55 ms maximum. This is an estimate from datasheet maxima, not a measured driver duration.
- Journal v2 uses 160-byte records. Each physical journal write is read back by the adapter: WREN (1 byte) + WRITE header/address (3 bytes) + 160-byte payload + READ header/address (3 bytes) + 160-byte readback = 327 bytes, or about 2.616 ms at 1 MHz before GPIO/CS and software overhead. A 3-replica commit is therefore at least 7.848 ms. A normal relocation has at least three journal commits (quarantine, erase intent, new mapping), about 23.544 ms of FRAM wire time; shedding adds another commit.

The simulator now models all three page-program commands and allows a deterministic power cut at each command boundary. The runtime transaction also commits a 160-byte journal-v2 erase intent before the NOR erase. Its NOR write estimate treats the 292-byte logical record as three page-program operations. Confirm the simulator constants against the selected RV datasheet before interpreting simulated latency; update the constants and regenerate results if they still encode the JV timings. Its CPU estimates are first-order values scaled for 4 MHz. They are not calibrated instruction-cycle measurements. The model intentionally labels these estimates and does not substitute for hardware timing.

## Watchdog acceptance rule

The external TPS3828 watchdog is nominally 1.6 s. Firmware toggles WDI only after a successful complete health cycle; driver polling loops do not service it. Therefore, a valid target timing result must include the complete worst-case successful health cycle, including storage reads, quarantine/erase-intent/mapping journal commits, all NOR writes/erases, ECC/CRC work, UART output, and the 250 ms loop delay.

Do not sign off watchdog margin based only on one NOR erase time. Capture GPIO markers around each health-cycle phase and measure repeated worst-case runs on the physical board. The acceptance limit must be based on the minimum watchdog timeout from the selected TI datasheet revision, with an explicit engineering margin. If the worst-case cycle cannot fit, redesign the scheduling or watchdog strategy; do not simply kick WDI from inside low-level driver loops.

## Outstanding measurements

- Actual MSI frequency and SPI SCK frequency on the Nucleo.
- NOR exact orderable suffix, JEDEC ID, and actual tPP/tSE behavior.
- FRAM RDID and 160-byte journal write/readback duration.
- Maximum complete health-cycle duration under healthy, degraded, and recovery workloads.
- TPS3828 RESET assertion/release timing and reset-line rise time.
- Watchdog timeout margin over voltage and temperature.

The firmware driver currently retains 20 ms page-program and 600 ms sector-erase software timeouts. These are conservative timeout ceilings, not expected operation times or guarantees of completion. The current supervisor, FeRAM and NOR combination has an operating-temperature intersection no wider than -40°C to +85°C, because the TPS3828 and MB85RS64T are rated to +85°C. Until these measurements exist, all target timing and watchdog-margin claims remain estimates.
