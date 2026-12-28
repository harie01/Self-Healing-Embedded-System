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
    wd->wdi_level = false;
    wd->output_enabled = false;
    wd->iwdg_enabled = false;
    wd->last_kick_ms = 0U;
    wd->kick_count = 0U;

    /* Leave PB1/WDI Hi-Z during early startup (TI TPS3823 floating-input policy). */
    if (hw->gpio_set_output) {
        hw->gpio_set_output(hw->ctx, wd->wdi_port, wd->wdi_bit, false);
    }
    if (enable_iwdg && hw->iwdg_init) {
        if (hw->iwdg_init(hw->ctx, BOARD_TPS3823_TIMEOUT_MS) == HW_OK) {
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
    wd->wdi_level = !wd->wdi_level;
    if (wd->hw->gpio_write) {
        wd->hw->gpio_write(wd->hw->ctx, wd->wdi_port, wd->wdi_bit, wd->wdi_level);
    }
    if (wd->iwdg_enabled && wd->hw->iwdg_refresh) {
        wd->hw->iwdg_refresh(wd->hw->ctx);
    }
    if (wd->hw->get_tick_ms) {
        wd->last_kick_ms = wd->hw->get_tick_ms(wd->hw->ctx);
    }
    wd->kick_count++;
}
