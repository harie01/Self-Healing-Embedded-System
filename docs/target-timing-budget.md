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
| NOR page-program internal time | 0.4 ms typical / 3 ms max per page | W25Q16JV datasheet |
| NOR 4 KiB sector-erase internal time | 45 ms typical / 400 ms max | W25Q16JV datasheet |

## Transfer-time estimates at 1 MHz

SPI transfer time is approximately bytes x 8 / clock frequency:
- 292-byte logical block plus 4-byte command/address: 2.368 ms; model rounds to 2.4 ms.
- A 292-byte logical NOR record spans two 256-byte pages, but the physical adapter issues three page-program commands: 256-byte payload, 32-byte ECC, then the final 4-byte CRC commit. Three WREN commands and three 4-byte command/address headers add 15 wire bytes, so the total transfer is about 2.456 ms at 1 MHz. Add three internal page-program times: approximately 3.656 ms typical (rounded model: 3.67 ms) and 11.456 ms maximum (rounded model: 11.46 ms).
- 128-byte FRAM journal record plus 3-byte command/address and 1-byte WREN: 1.056 ms; model rounds to 1.06 ms.

The simulator now models all three page-program commands and allows a deterministic power cut at each command boundary. Its NOR write estimate treats the 292-byte logical record as three page-program operations. Its CPU estimates are first-order values scaled for 4 MHz. They are not calibrated instruction-cycle measurements. The model intentionally labels these estimates and does not substitute for hardware timing.

## Watchdog acceptance rule

The external TPS3828 watchdog is nominally 1.6 s. Firmware toggles WDI only after a successful complete health cycle; driver polling loops do not service it. Therefore, a valid target timing result must include the complete worst-case successful health cycle, including storage reads, all writes/erases, ECC/CRC work, UART output, and the 250 ms loop delay.

Do not sign off watchdog margin based only on one NOR erase time. Capture GPIO markers around each health-cycle phase and measure repeated worst-case runs on the physical board. The acceptance limit must be based on the minimum watchdog timeout from the selected TI datasheet revision, with an explicit engineering margin. If the worst-case cycle cannot fit, redesign the scheduling or watchdog strategy; do not simply kick WDI from inside low-level driver loops.

## Outstanding measurements

- Actual MSI frequency and SPI SCK frequency on the Nucleo.
- NOR exact orderable suffix, JEDEC ID, and actual tPP/tSE behavior.
- FRAM RDID and 128-byte commit duration.
- Maximum complete health-cycle duration under healthy, degraded, and recovery workloads.
- TPS3828 RESET assertion/release timing and reset-line rise time.
- Watchdog timeout margin over voltage and temperature.

Until these measurements exist, all target timing and watchdog-margin claims remain estimates.
