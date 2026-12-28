#ifndef AEGIS_WATCHDOG_H
#define AEGIS_WATCHDOG_H

/*
 * Package B / G: External TPS3823-33DBVR watchdog supervisor (PB1/WDI).
 *
 * Provisional Rev A policy (per TI SLVS165O Rev O):
 *   - Keep PB1/WDI high-impedance during reset and early peripheral init.
 *   - Call aegis_watchdog_enable_output() only after engine init and health loop start.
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
