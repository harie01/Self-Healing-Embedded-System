#ifndef AEGIS_WATCHDOG_H
#define AEGIS_WATCHDOG_H

/*
 * External watchdog supervisor on PB1/WDI: TPS3823 on Rev A, TPS3828 on Nucleo.
 *
 * Startup and service policy (per TI SLVS165O Rev O):
 *   - Keep the MCU PB1/WDI pin high-impedance during reset and early peripheral init.
 *   - Fit an external 1k pull-down at the supervisor WDI pin; TI states Hi-Z otherwise
 *     generates internal pulses and disables timeout-based reset.
 *   - Enable the MCU output after engine init; first successful kick must be falling.
 *   - Service WDI only after a complete successful health cycle (never inside poll loops).
 *
 * NOTE: Internal STM32 IWDG is NOT enabled by default on Rev A until bench-validated.
 */

#include "stm32l432_hal_if.h"

typedef struct {
    const aegis_hw_ops_t *hw;
    uint8_t wdi_port;
    uint8_t wdi_bit;
    bool wdi_level;
    bool output_enabled;
    bool iwdg_enabled;
    uint32_t last_kick_ms;
    uint32_t kick_count;
} aegis_watchdog_t;

void aegis_watchdog_init(aegis_watchdog_t *wd, const aegis_hw_ops_t *hw,
                         uint8_t wdi_port, uint8_t wdi_bit, bool enable_iwdg);
void aegis_watchdog_enable_output(aegis_watchdog_t *wd);
void aegis_watchdog_kick(aegis_watchdog_t *wd);

#endif /* AEGIS_WATCHDOG_H */
