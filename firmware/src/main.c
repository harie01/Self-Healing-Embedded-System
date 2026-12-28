#include "board_pins.h"
#include "stm32l432_hal_if.h"
#include "w25q16jv.h"
#include "mb85rs64v.h"
#include "aegismem_phys_hal.h"
#include "aegismem_engine.h"
#include "watchdog.h"
#include "uart_diag.h"
#include "env_monitor.h"

extern uint32_t aegis_golden_core_compute_crc(void);
extern bool     aegis_golden_core_header_valid(void);
extern bool     aegis_golden_core_verify_crc(void);

int main(void) {
    aegis_hw_ops_t hw;
    w25q16_t nor;
    mb85rs64v_t fram;
    aegis_phys_hal_t phal;
    aegis_storage_t storage;
    aegis_engine_t eng;
    aegis_watchdog_t wd;
    aegis_env_reading_t env;
    aegis_telemetry_pkt_t pkt;

    uint8_t nor_id[3] = { 0U, 0U, 0U };
    uint8_t fram_id[4] = { 0U, 0U, 0U, 0U };
    bool nor_ok;
    bool fram_ok;
    bool env_ok;
    bool engine_ok = false;
    bool golden_ok;

    if (stm32l432_board_init(&hw) != HW_OK) {
        for (;;) { }
    }

    /* Package B: leave PB1/WDI Hi-Z during early startup */
    aegis_watchdog_init(&wd, &hw, BOARD_PIN_WDI_PORT, BOARD_PIN_WDI_BIT, false);

    (void)w25q16_init(&nor, &hw, BOARD_PIN_NOR_CS_PORT, BOARD_PIN_NOR_CS_BIT);
    (void)mb85rs64v_init(&fram, &hw, BOARD_PIN_FRAM_CS_PORT, BOARD_PIN_FRAM_CS_BIT);
    aegis_phys_hal_init(&phal, &nor, &fram);
    aegis_phys_hal_bind_storage(&phal, &storage);

    (void)w25q16_read_jedec_id(&nor, nor_id);
    (void)mb85rs64v_read_id(&fram, fram_id);

    nor_ok = w25q16_is_approved_jedec_id(nor_id);
    fram_ok = (fram_id[0] == MB85RS64V_ID_BYTE0 &&
               fram_id[1] == MB85RS64V_ID_BYTE1 &&
               fram_id[2] == MB85RS64V_ID_BYTE2 &&
               fram_id[3] == MB85RS64V_ID_BYTE3);
    golden_ok = aegis_golden_core_header_valid() && aegis_golden_core_verify_crc();

    /* Package G: never fabricate 3300 mV or 0 C when ADC is unsupported */
    env_ok = (env_monitor_sample(&hw, &env) == HW_OK);
    (void)uart_diag_print_status_banner(&hw, nor_id, fram_id,
                                        env_ok, env_ok ? env.temp_deci_c : 0,
                                        env_ok ? env.vdd_mv : 0U,
                                        stm32l432_get_reset_cause());

    /* Package A + G: boot the REAL AegisMem engine over physical NOR + FRAM storage */
    if (nor_ok && fram_ok && golden_ok) {
#ifdef AEGIS_FACTORY_PROVISION
        /*
         * One-time manufacturing image only. It erases/programs the reserved
         * NOR sectors and FRAM journal. Reflash the normal image afterwards.
         */
        phal.golden_write_unlocked = true;
        engine_ok = (aegis_engine_factory_init_storage(&eng, AEGIS_MODE_AEGISMEM, &storage) == AEGIS_OK);
        phal.golden_write_unlocked = false;
#else
        engine_ok = (aegis_engine_cold_boot_storage(
            &eng, AEGIS_MODE_AEGISMEM, &storage,
            aegis_engine_default_golden_crc()) == AEGIS_OK);
#endif
    }

    /* Active-low LEDs: FAULT on if any check failed; RECOVERED stays OFF until verified recovery */
#ifdef AEGIS_FACTORY_PROVISION
    (void)uart_diag_print(&hw, engine_ok
        ? "FACTORY PROVISION: PASS\r\n"
        : "FACTORY PROVISION: FAIL\r\n");
#else
    (void)uart_diag_print(&hw, engine_ok
        ? "ENGINE BOOT: PASS\r\n"
        : "ENGINE BOOT: FAIL\r\n");
#endif

    hw.gpio_write(hw.ctx, BOARD_PIN_FAULT_LED_PORT, BOARD_PIN_FAULT_LED_BIT, engine_ok);
    hw.gpio_write(hw.ctx, BOARD_PIN_RECOVERED_LED_PORT, BOARD_PIN_RECOVERED_LED_BIT, true);

    /* Begin explicit WDI edge servicing ONLY after engine init and health loop start */
    aegis_watchdog_enable_output(&wd);

    for (;;) {
        bool healthy_cycle = false;
        if (engine_ok && aegis_engine_tick(&eng, &pkt) == AEGIS_OK) {
            bool recovered = (eng.metrics.relocations_succeeded > 0U);
            bool degraded = (eng.map.sys_state != SYS_NORMAL);
            hw.gpio_write(hw.ctx, BOARD_PIN_FAULT_LED_PORT, BOARD_PIN_FAULT_LED_BIT, !degraded);
            hw.gpio_write(hw.ctx, BOARD_PIN_RECOVERED_LED_PORT, BOARD_PIN_RECOVERED_LED_BIT, !recovered);
            (void)uart_diag_send_telemetry(&hw, &pkt);
            healthy_cycle = (eng.map.sys_state != SYS_CRASHED);
        }
        /* Service WDI ONLY after a complete successful health cycle */
        if (healthy_cycle) {
            aegis_watchdog_kick(&wd);
        }
        if (hw.delay_ms) {
            hw.delay_ms(hw.ctx, 250U);
        }
    }
}
