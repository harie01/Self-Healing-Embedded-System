#include "board_pins.h"
#include "stm32l432_hal_if.h"
#include "w25q16rv.h"
#include "mb85rs64v.h"
#include "mb85rc64ta.h"
#include "aegismem_phys_hal.h"
#include "aegismem_engine.h"
#include "health_policy.h"
#include "watchdog.h"
#include "uart_diag.h"
#include "aegismem_stack_watermark.h"
#include "env_monitor.h"
#include "fault_record.h"
#include "device_profiles.h"
#include <string.h>

extern uint32_t aegis_golden_core_compute_crc(void);
extern bool     aegis_golden_core_header_valid(void);
extern bool     aegis_golden_core_verify_crc(void);

#define AEGIS_SAFE_MODE_MAGIC 0x53414645UL
#define AEGIS_SAFE_MODE_MAGIC_INV (~AEGIS_SAFE_MODE_MAGIC)

typedef struct {
    volatile uint32_t magic;
    volatile uint32_t magic_inverse;
    volatile uint32_t reset_count;
    volatile uint32_t last_reason;
} aegis_safe_mode_record_t;

/* Retained across MCU resets; the linker marks this section NOLOAD. */
__attribute__((section(".noinit"), used))
static aegis_safe_mode_record_t g_safe_mode_record;

static void aegis_physical_progress_watchdog(void *ctx) {
    aegis_watchdog_kick((aegis_watchdog_t *)ctx);
}

static void aegis_enter_safe_mode(const aegis_hw_ops_t *hw,
                                  aegis_watchdog_t *wd,
                                  aegis_err_t reason) {
    if (g_safe_mode_record.magic != AEGIS_SAFE_MODE_MAGIC ||
        g_safe_mode_record.magic_inverse != AEGIS_SAFE_MODE_MAGIC_INV) {
        g_safe_mode_record.magic = AEGIS_SAFE_MODE_MAGIC;
        g_safe_mode_record.magic_inverse = AEGIS_SAFE_MODE_MAGIC_INV;
        g_safe_mode_record.reset_count = 0U;
        g_safe_mode_record.last_reason = 0U;
    }
    if (g_safe_mode_record.reset_count < UINT32_MAX) {
        g_safe_mode_record.reset_count++;
    }
    g_safe_mode_record.last_reason = (uint32_t)(int32_t)reason;

    (void)uart_diag_print(hw, "\r\n=== AEGISMEM DIAGNOSTIC SAFE MODE ===\r\n");
    (void)uart_diag_print(hw, "External storage/application service is disabled.\r\n");
    (void)uart_diag_print_hex32(hw, "SAFE MODE ERROR : ", (uint32_t)(int32_t)reason);
    (void)uart_diag_print_hex32(hw, "RESET COUNT     : ", g_safe_mode_record.reset_count);

    hw->gpio_write(hw->ctx, BOARD_PIN_FAULT_LED_PORT, BOARD_PIN_FAULT_LED_BIT, false);
    hw->gpio_write(hw->ctx, BOARD_PIN_RECOVERED_LED_PORT, BOARD_PIN_RECOVERED_LED_BIT, true);

    uint32_t heartbeat = 0U;
    for (;;) {
        /* Safe mode is a separate, storage-independent diagnostic state. */
        aegis_watchdog_kick(wd);
        if ((heartbeat & 3U) == 0U) {
            (void)uart_diag_print_hex32(hw, "SAFE MODE ALIVE, RESET COUNT: ",
                                        g_safe_mode_record.reset_count);
            (void)uart_diag_print_hex32(hw, "LAST ERROR: ", g_safe_mode_record.last_reason);
        }
        heartbeat++;
        if (hw->delay_ms != NULL) {
            hw->delay_ms(hw->ctx, 250U);
        }
    }
}

int main(void) {
    aegis_hw_ops_t hw;
    w25q16_t nor;
    mb85rs64v_t fram;
#if defined(AEGIS_BOARD_B2M)
    mb85rs64v_t fram_spi1;
    mb85rc64ta_t fram_i2c;
#endif
    aegis_phys_hal_t phal;
    aegis_storage_t storage;
    aegis_engine_t eng;
    aegis_watchdog_t wd;
    aegis_env_reading_t env;
    aegis_telemetry_pkt_t pkt;
    memset(&pkt, 0, sizeof(pkt));
    aegis_telemetry_policy_t telemetry_policy = { { 0U }, 0U, false };

    uint8_t nor_id[3] = { 0U, 0U, 0U };
    uint8_t fram_id[4] = { 0U, 0U, 0U, 0U };
#if defined(AEGIS_BOARD_B2M)
    uint8_t fram_spi1_id[4] = { 0U, 0U, 0U, 0U };
#endif
    const aegis_mem_profile_t *nor_profile = NULL;
    const aegis_mem_profile_t *fram_profile = NULL;
#if defined(AEGIS_BOARD_B2M)
    const aegis_mem_profile_t *fram_spi1_profile = NULL;
    const aegis_mem_profile_t *fram_i2c_profile = NULL;
#endif
    const aegis_supervisor_profile_t *supervisor_profile = NULL;
    bool nor_profile_ok = false;
    bool fram_profile_ok = false;
#if defined(AEGIS_BOARD_B2M)
    bool fram_spi1_profile_ok = false;
    bool fram_i2c_profile_ok = false;
    bool fram0_ok = false;
    bool fram1_ok = false;
    bool fram2_ok = false;
    uint8_t fram_domains_healthy = 0U;
#endif
    bool supervisor_profile_ok = false;
    bool nor_ok;
    bool fram_ok;
    hw_status_t nor_init_rc;
    hw_status_t fram_init_rc;
#if defined(AEGIS_BOARD_B2M)
    hw_status_t fram_spi1_init_rc = HW_ERR_BUS;
    hw_status_t fram_i2c_init_rc = HW_ERR_BUS;
    hw_status_t fram_i2c_probe_rc = HW_ERR_BUS;
    hw_status_t fram_i2c_self_test_rc = HW_ERR_BUS;
    hw_status_t fram_spi1_id_rc = HW_ERR_BUS;
#endif
    hw_status_t nor_id_rc = HW_ERR_BUS;
    hw_status_t fram_id_rc = HW_ERR_BUS;
    bool env_ok;
    bool engine_ok = false;
    bool golden_ok;
    aegis_err_t boot_status = AEGIS_ERR_INVALID_ARG;
    uint32_t last_fault_event_sequence = 0U;
    uint32_t last_stack_reported = 0U;
    uint32_t boot_start_cycles = 0U;
    uint32_t max_tick_cycles = 0U;
    uint32_t max_health_cycle_us = 0U;
    bool cycle_counter_ok = false;

    if (stm32l432_board_init(&hw) != HW_OK) {
        for (;;) { }
    }
    cycle_counter_ok = stm32l432_cycle_counter_init();
    if (cycle_counter_ok) {
        boot_start_cycles = stm32l432_cycle_count();
    }

    /* Keep MCU PB1 Hi-Z during startup; external 1k WDI pulldown keeps TPS3828 active. */
    aegis_watchdog_init(&wd, &hw, BOARD_PIN_WDI_PORT, BOARD_PIN_WDI_BIT, true);
    /* WDI starts high; falling edges are emitted only at verified progress checkpoints. */
    aegis_watchdog_enable_output(&wd);

    nor_init_rc = w25q16_init(&nor, &hw, BOARD_PIN_NOR_CS_PORT, BOARD_PIN_NOR_CS_BIT);
#if defined(AEGIS_BOARD_B2M)
    fram_init_rc = mb85rs64v_init_bus(&fram, &hw, BOARD_PIN_FRAM_CS_PORT,
                                      BOARD_PIN_FRAM_CS_BIT, true);
    fram_spi1_init_rc = mb85rs64v_init_bus(&fram_spi1, &hw, BOARD_PIN_FRAM1_CS_PORT,
                                           BOARD_PIN_FRAM1_CS_BIT, false);
    fram_i2c_init_rc = mb85rc64ta_init(&fram_i2c, &hw, MB85RC64TA_DEFAULT_ADDRESS);
    aegis_phys_hal_init_3domain(&phal, &nor, &fram, &fram_spi1, &fram_i2c);
#else
    fram_init_rc = mb85rs64v_init(&fram, &hw, BOARD_PIN_FRAM_CS_PORT, BOARD_PIN_FRAM_CS_BIT);
    aegis_phys_hal_init(&phal, &nor, &fram);
#endif
    aegis_phys_hal_set_progress_callback(&phal, aegis_physical_progress_watchdog, &wd);
    aegis_phys_hal_bind_storage(&phal, &storage);

    if (nor_init_rc == HW_OK) {
        nor_id_rc = w25q16_read_jedec_id(&nor, nor_id);
    }
    if (fram_init_rc == HW_OK) {
        fram_id_rc = mb85rs64v_read_id(&fram, fram_id);
    }
#if defined(AEGIS_BOARD_B2M)
    if (fram_spi1_init_rc == HW_OK) {
        fram_spi1_id_rc = mb85rs64v_read_id(&fram_spi1, fram_spi1_id);
    }
    if (fram_i2c_init_rc == HW_OK) {
        fram_i2c_probe_rc = mb85rc64ta_probe(&fram_i2c);
        if (fram_i2c_probe_rc == HW_OK) {
            fram_i2c_self_test_rc = mb85rc64ta_self_test(&fram_i2c);
        }
    }
#endif

    if (nor_id_rc == HW_OK) nor_profile = aegis_find_nor_profile_by_id(nor_id);
    if (fram_id_rc == HW_OK) fram_profile = aegis_find_fram_profile_by_id(fram_id);
#if defined(AEGIS_BOARD_B2M)
    if (fram_spi1_id_rc == HW_OK) fram_spi1_profile = aegis_find_fram_profile_by_id(fram_spi1_id);
    fram_i2c_profile = aegis_find_i2c_fram_profile("MB85RC64TA");
#endif
    supervisor_profile = aegis_get_supervisor_profile(BOARD_SUPERVISOR_OPEN_DRAIN_RESET != 0U);

    nor_profile_ok = nor_profile != NULL && nor_profile->approved_for_default &&
                     strcmp(nor_profile->mpn, "W25Q16RVCNJM") == 0 &&
                     nor_profile->capacity_bytes == (2U * 1024U * 1024U) &&
                     nor_profile->page_size_bytes == 256U &&
                     nor_profile->erase_sector_bytes == 4096U &&
                     BOARD_SPI1_SCK_HZ <= nor_profile->max_spi_hz;
#if defined(AEGIS_BOARD_B2M)
    fram0_ok = (fram_init_rc == HW_OK) && (fram_id_rc == HW_OK) &&
               mb85rs64v_is_supported_id(fram_id) &&
               fram_profile != NULL && fram_profile->approved_for_default &&
               strcmp(fram_profile->mpn, "MB85RS64TPNF-G-AME2") == 0 &&
               fram_profile->capacity_bytes == 8192U &&
               BOARD_SPI3_SCK_HZ <= fram_profile->max_spi_hz;
    fram_spi1_profile_ok = fram_spi1_profile != NULL && fram_spi1_profile->approved_for_default &&
                           strcmp(fram_spi1_profile->mpn, "MB85RS64TPNF-G-AME2") == 0 &&
                           fram_spi1_profile->capacity_bytes == 8192U &&
                           BOARD_SPI1_SCK_HZ <= fram_spi1_profile->max_spi_hz;
    fram1_ok = (fram_spi1_init_rc == HW_OK) && (fram_spi1_id_rc == HW_OK) &&
               mb85rs64v_is_supported_id(fram_spi1_id) && fram_spi1_profile_ok;
    fram_i2c_profile_ok = fram_i2c_profile != NULL && fram_i2c_profile->approved_for_default &&
                          strcmp(fram_i2c_profile->mpn, "MB85RC64TA") == 0 &&
                          fram_i2c_profile->capacity_bytes == 8192U &&
                          BOARD_I2C1_SCL_HZ <= 1000000U;
    fram2_ok = (fram_i2c_init_rc == HW_OK) && (fram_i2c_probe_rc == HW_OK) &&
               (fram_i2c_self_test_rc == HW_OK) && fram_i2c_profile_ok;
    fram_domains_healthy = aegis_phys_hal_three_domain_count(fram0_ok, fram1_ok, fram2_ok);
    fram_profile_ok = aegis_phys_hal_three_domain_quorum_ready(fram0_ok, fram1_ok, fram2_ok);
#else
    fram_profile_ok = fram_profile != NULL && fram_profile->approved_for_default &&
                      strcmp(fram_profile->mpn, "MB85RS64TPNF-G-AME2") == 0 &&
                      fram_profile->capacity_bytes == 8192U &&
                      BOARD_SPI1_SCK_HZ <= fram_profile->max_spi_hz;
#endif
    supervisor_profile_ok = supervisor_profile != NULL &&
                            supervisor_profile->open_drain_reset &&
                            strcmp(supervisor_profile->mpn, "TPS3828-33DBVR") == 0 &&
                            supervisor_profile->wdi_timeout_min_ms == BOARD_SUPERVISOR_TIMEOUT_MIN_MS &&
                            supervisor_profile->wdi_timeout_nom_ms == BOARD_SUPERVISOR_TIMEOUT_TYP_MS &&
                            supervisor_profile->wdi_timeout_max_ms == BOARD_SUPERVISOR_TIMEOUT_MAX_MS;

    nor_ok = (nor_init_rc == HW_OK) && (nor_id_rc == HW_OK) &&
             w25q16_is_approved_jedec_id(nor_id) && nor_profile_ok;
#if defined(AEGIS_BOARD_B2M)
    /* Operational image tolerates one failed FRAM domain; factory provisioning
     * remains all-three-only because it creates the initial durable quorum. */
    fram_ok = fram_profile_ok;
#ifdef AEGIS_FACTORY_PROVISION
    fram_ok = (fram_domains_healthy == 3U);
#endif
#else
    fram_ok = (fram_init_rc == HW_OK) && (fram_id_rc == HW_OK) &&
              mb85rs64v_is_supported_id(fram_id) && fram_profile_ok;
#endif
    if (!nor_profile_ok || !fram_profile_ok || !supervisor_profile_ok) {
        boot_status = AEGIS_ERR_DEVICE_PROFILE;
    }
    golden_ok = aegis_golden_core_header_valid() && aegis_golden_core_verify_crc();

    /* Package G: never fabricate 3300 mV or 0 C when ADC is unsupported */
    env_ok = (env_monitor_sample(&hw, &env) == HW_OK);
    (void)uart_diag_print_status_banner(&hw, nor_id, fram_id,
                                        env_ok, env_ok ? env.temp_deci_c : 0,
                                        env_ok ? env.vdd_mv : 0U,
                                        stm32l432_get_reset_cause());
    if (nor_profile_ok) (void)uart_diag_print(&hw, "NOR BOM PROFILE: W25Q16RVCNJM (RV-M)\r\n");
#if defined(AEGIS_BOARD_B2M)
    if (fram_profile_ok) {
        (void)uart_diag_print(&hw, "FRAM TOPOLOGY: R0 SPI3 + R1 SPI1 + R2 I2C1\r\n");
        (void)uart_diag_print(&hw, "FRAM BOM: 2x MB85RS64TPNF-G-AME2 + 1x MB85RC64TA\r\n");
        (void)uart_diag_print(&hw, "I2C1 PROFILE: MB85RC64TA address 0x50, 100 kHz initial\r\n");
        (void)uart_diag_print(&hw, fram0_ok ? "R0 SPI3: READY\r\n" : "R0 SPI3: OFFLINE\r\n");
        (void)uart_diag_print(&hw, fram1_ok ? "R1 SPI1: READY\r\n" : "R1 SPI1: OFFLINE\r\n");
        (void)uart_diag_print(&hw, fram2_ok ? "R2 I2C1: READY\r\n" : "R2 I2C1: OFFLINE\r\n");
        if (fram_domains_healthy == 2U) {
            (void)uart_diag_print(&hw, "FRAM DEGRADED: 2/3 domains; journal and wear quorum required\r\n");
        }
#ifdef AEGIS_FACTORY_PROVISION
        if (fram_domains_healthy != 3U) {
            (void)uart_diag_print(&hw, "FACTORY PROVISION REQUIRES ALL 3 FRAM DOMAINS\r\n");
        }
#endif
    } else {
        (void)uart_diag_print(&hw, "FRAM QUORUM UNAVAILABLE: at least 2 of 3 domains required\r\n");
    }
#else
    if (fram_profile_ok) (void)uart_diag_print(&hw, "FRAM BOM PROFILE: MB85RS64TPNF-G-AME2\r\n");
#endif
    if (supervisor_profile_ok) {
        (void)uart_diag_print(&hw, "SUPERVISOR BOM PROFILE: TPS3828-33DBVR\r\n");
        (void)uart_diag_print_hex32(&hw, "TPS3828 WDI MIN MS: ", supervisor_profile->wdi_timeout_min_ms);
        (void)uart_diag_print_hex32(&hw, "TPS3828 WDI TYP MS: ", supervisor_profile->wdi_timeout_nom_ms);
        (void)uart_diag_print_hex32(&hw, "TPS3828 WDI MAX MS: ", supervisor_profile->wdi_timeout_max_ms);
    }
    if (aegis_stack_watermark_initialized != 0U) {
        uint32_t stack_used = aegis_stack_watermark_sample();
        last_stack_reported = aegis_stack_watermark_peak_used_bytes;
        (void)uart_diag_print_hex32(&hw, "STACK HIGH-WATER BYTES: ", last_stack_reported);
        (void)uart_diag_print_hex32(&hw, "STACK BUDGET BYTES: ",
                                    AEGIS_STACK_WATERMARK_MAX_BUDGET_BYTES);
        (void)uart_diag_print_hex32(&hw, "STACK CURRENT BYTES: ", stack_used);
    } else {
        (void)uart_diag_print(&hw, "STACK WATERMARK: UNAVAILABLE\r\n");
    }
    if (aegis_fault_record_valid()) {
        (void)uart_diag_print_hex32(&hw, "RETAINED FAULT EXCEPTION: ",
                                    g_aegis_fault_record.exception_number);
        (void)uart_diag_print_hex32(&hw, "RETAINED FAULT CFSR: ",
                                    g_aegis_fault_record.cfsr);
        (void)uart_diag_print_hex32(&hw, "RETAINED FAULT HFSR: ",
                                    g_aegis_fault_record.hfsr);
        (void)uart_diag_print_hex32(&hw, "RETAINED FAULT COUNT: ",
                                    g_aegis_fault_record.occurrence_count);
        aegis_fault_record_clear();
    }

    /* Package A + G: boot the REAL AegisMem engine over physical NOR + FRAM storage */
    if (nor_ok && fram_ok && golden_ok && supervisor_profile_ok) {
#ifdef AEGIS_FACTORY_PROVISION
        /*
         * One-time manufacturing image only. It erases/programs the reserved
         * NOR sectors and FRAM journal. Reflash the normal image afterwards.
         */
        /*
         * A newly shipped FRAM array has no guaranteed erased value. The
         * factory image owns this destructive operation and always rewrites
         * every journal slot to the wire format's 0xFF blank state before
         * provisioning. If power is lost, rerunning this image repeats the
         * complete wipe before any journal record is created.
         */
        aegis_err_t wipe_rc = aegis_phys_hal_factory_reset_journal(&phal);
        if (wipe_rc == AEGIS_OK) {
            wipe_rc = aegis_phys_hal_factory_prepare_spares(&phal);
        }
        boot_status = wipe_rc;
        if (wipe_rc == AEGIS_OK) {
            phal.golden_write_unlocked = true;
            boot_status = aegis_engine_factory_init_storage(&eng, AEGIS_MODE_AEGISMEM, &storage);
            engine_ok = (boot_status == AEGIS_OK);
            phal.golden_write_unlocked = false;
        }
#else
        boot_status = aegis_engine_cold_boot_storage(
            &eng, AEGIS_MODE_AEGISMEM, &storage,
            aegis_engine_default_golden_crc());
        engine_ok = aegis_boot_result_is_usable(boot_status);
#endif
    }

    if (boot_status != AEGIS_ERR_DEVICE_PROFILE) {
        if (!nor_ok) boot_status = AEGIS_ERR_BUS_ERROR;
        else if (!fram_ok) boot_status = AEGIS_ERR_BUS_ERROR;
        else if (!golden_ok) boot_status = AEGIS_ERR_CRC_MISMATCH;
    }

    if (cycle_counter_ok) {
        uint32_t boot_cycles = stm32l432_cycle_count() - boot_start_cycles;
        uint32_t watchdog_window_cycles = (uint32_t)(
            ((uint64_t)stm32l432_get_sysclk_hz() * BOARD_SUPERVISOR_TIMEOUT_MIN_MS) / 1000ULL);
        (void)uart_diag_print_hex32(&hw, "BOOT CYCLES CUMULATIVE: ", boot_cycles);
        (void)uart_diag_print_hex32(&hw, "TPS3828 MIN WINDOW CYCLES: ", watchdog_window_cycles);
    } else {
        (void)uart_diag_print(&hw, "DWT CYCLE COUNTER: UNAVAILABLE\r\n");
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

    /* Drive WDI high; the first successful health-cycle kick creates a falling edge. */
    aegis_watchdog_enable_output(&wd);

    if (!engine_ok) {
        aegis_enter_safe_mode(&hw, &wd, boot_status);
    }

    for (;;) {
        bool healthy_cycle = false;
        uint64_t health_cycle_start_us = (hw.get_time_us != NULL)
            ? hw.get_time_us(hw.ctx) : 0ULL;
        if (engine_ok) {
            /* Snapshot durable logical state and DWT start before the bounded engine step. */
            aegis_fault_map_t progress_before = eng.map;
            uint32_t tick_start_cycles = cycle_counter_ok ? stm32l432_cycle_count() : 0U;
            aegis_err_t tick_rc = aegis_engine_tick(&eng, &pkt);
            if (cycle_counter_ok) {
                uint32_t tick_cycles = stm32l432_cycle_count() - tick_start_cycles;
                if (tick_cycles > max_tick_cycles) {
                    max_tick_cycles = tick_cycles;
                    (void)uart_diag_print_hex32(&hw, "MAX ENGINE TICK CYCLES: ", max_tick_cycles);
                }
            }
            if (tick_rc != AEGIS_OK && tick_rc != AEGIS_ERR_NO_SPARE &&
                tick_rc != AEGIS_ERR_RECOVERY_PENDING) {
                aegis_enter_safe_mode(&hw, &wd, tick_rc);
            }
            const aegis_fault_event_t *fault_event = aegis_engine_fault_event_get(&eng, 0U);
            if (fault_event != NULL && fault_event->sequence != last_fault_event_sequence) {
                (void)uart_diag_print_fault_event(&hw, fault_event);
                last_fault_event_sequence = fault_event->sequence;
            }
            bool recovered = (eng.metrics.relocations_succeeded > 0U);
            bool degraded = (eng.map.sys_state != SYS_NORMAL);
            hw.gpio_write(hw.ctx, BOARD_PIN_FAULT_LED_PORT, BOARD_PIN_FAULT_LED_BIT, !degraded);
            hw.gpio_write(hw.ctx, BOARD_PIN_RECOVERED_LED_PORT, BOARD_PIN_RECOVERED_LED_BIT, !recovered);
            /* The engine encodes telemetry on OK and on an explicit NO_SPARE (fail-closed). */
            if ((tick_rc == AEGIS_OK || tick_rc == AEGIS_ERR_NO_SPARE ||
                 tick_rc == AEGIS_ERR_RECOVERY_PENDING) &&
                aegis_is_telemetry_alive(&eng) &&
                uart_diag_telemetry_due(&telemetry_policy, &pkt)) {
                (void)uart_diag_send_telemetry(&hw, &pkt);
            }
            (void)uart_diag_poll_command(&hw, &eng, &phal);
            healthy_cycle = aegis_health_cycle_may_service_watchdog(
                tick_rc, eng.map.sys_state, &progress_before, &eng.map);
        }
        /* Service WDI only when the health policy allows it (firmware/src/health_policy.c) */
        if (healthy_cycle) {
            aegis_watchdog_kick(&wd);
        }
        if (hw.delay_ms) {
            hw.delay_ms(hw.ctx, 250U);
        }
        (void)aegis_stack_watermark_sample();
        if (aegis_stack_watermark_initialized != 0U) {
            uint32_t stack_peak = aegis_stack_watermark_peak_used_bytes;
            if (stack_peak > last_stack_reported) {
                last_stack_reported = stack_peak;
                (void)uart_diag_print_hex32(&hw, "STACK HIGH-WATER BYTES: ", stack_peak);
            }
            if (!aegis_stack_watermark_within_budget()) {
                (void)uart_diag_print(&hw, "STACK BUDGET EXCEEDED; ENTERING SAFE MODE\r\n");
                aegis_enter_safe_mode(&hw, &wd, AEGIS_ERR_STACK_BUDGET);
            }
        }
        if (hw.get_time_us != NULL) {
            uint64_t elapsed_us = hw.get_time_us(hw.ctx) - health_cycle_start_us;
            uint32_t cycle_us = (elapsed_us > UINT32_MAX)
                ? UINT32_MAX : (uint32_t)elapsed_us;
            if (cycle_us > max_health_cycle_us) {
                max_health_cycle_us = cycle_us;
                (void)uart_diag_print_hex32(&hw, "MAX COMPLETE HEALTH CYCLE US: ",
                                            max_health_cycle_us);
            }
        }
    }
}
