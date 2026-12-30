#include "watchdog.h"
#include "board_pins.h"

void aegis_watchdog_init(aegis_watchdog_t *wd, const aegis_hw_ops_t *hw,
                         uint8_t wdi_port, uint8_t wdi_bit, bool enable_iwdg) {
    if (!wd || !hw) {
        return;
    }
    wd->hw = hw;
    wd->wdi_port = wdi_port;
    wd->wdi_bit = wdi_bit;
    /* Enable-output drives this high; first healthy kick creates a falling edge. */
    wd->wdi_level = true;
    wd->output_enabled = false;
    wd->iwdg_enabled = false;
    wd->last_kick_ms = 0U;
    wd->kick_count = 0U;

    /* MCU pin remains Hi-Z during early startup. The required external 1k pulldown
     * keeps TPS3828 WDI low and its watchdog active while the MCU is reset/booting.
     * Start the output high so the first successful kick creates the required
     * falling edge (TI Rev O specifies negative-edge watchdog triggering). */
    if (hw->gpio_set_output) {
        hw->gpio_set_output(hw->ctx, wd->wdi_port, wd->wdi_bit, false);
    }
    if (enable_iwdg && hw->iwdg_init) {
        if (hw->iwdg_init(hw->ctx, BOARD_INTERNAL_WATCHDOG_TIMEOUT_MS) == HW_OK) {
            wd->iwdg_enabled = true;
        }
    }
}

void aegis_watchdog_enable_output(aegis_watchdog_t *wd) {
    if (!wd || !wd->hw || wd->output_enabled) {
        return;
    }
    if (wd->hw->gpio_write) {
        wd->hw->gpio_write(wd->hw->ctx, wd->wdi_port, wd->wdi_bit, wd->wdi_level);
    }
    if (wd->hw->gpio_set_output) {
        wd->hw->gpio_set_output(wd->hw->ctx, wd->wdi_port, wd->wdi_bit, true);
    }
    wd->output_enabled = true;
}

void aegis_watchdog_kick(aegis_watchdog_t *wd) {
    if (!wd || !wd->hw || !wd->output_enabled) {
        return;
    }
    /*
     * TPS3828 is negative-edge triggered. A toggle alternates between a
     * falling edge and a rising edge, so every second service call was not
     * actually refreshing the external watchdog. Emit a complete pulse on
     * every health-approved kick: high, then low. GPIO writes are separated
     * by the function-call/register-write latency, comfortably above 100 ns.
     */
    if (wd->hw->gpio_write) {
        wd->hw->gpio_write(wd->hw->ctx, wd->wdi_port, wd->wdi_bit, true);
#if defined(__arm__) || defined(__thumb__)
        /* Eight NOPs preserve at least 100 ns high time at an 80 MHz core clock. */
        __asm volatile("nop\n nop\n nop\n nop\n nop\n nop\n nop\n nop" ::: "memory");
#endif
        wd->hw->gpio_write(wd->hw->ctx, wd->wdi_port, wd->wdi_bit, false);
    }
    wd->wdi_level = false;
    if (wd->iwdg_enabled && wd->hw->iwdg_refresh) {
        wd->hw->iwdg_refresh(wd->hw->ctx);
    }
    if (wd->hw->get_tick_ms) {
        wd->last_kick_ms = wd->hw->get_tick_ms(wd->hw->ctx);
    }
    wd->kick_count++;
}
