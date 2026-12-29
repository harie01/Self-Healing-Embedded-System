#include <stdio.h>
#include <string.h>

#include "board_pins.h"
#include "w25q16rv.h"
#include "mb85rs64v.h"
#include "aegismem_phys_hal.h"
#include "aegismem_engine.h"
#include "aegismem_hal.h"
#include "aegismem_journal.h"
#include "watchdog.h"
#include "uart_diag.h"
#include "env_monitor.h"
#include "health_policy.h"

extern uint32_t aegis_golden_core_compute_crc(void);
extern bool     aegis_golden_core_header_valid(void);

/* Always-active test harness (never stripped by -DNDEBUG). */
static int g_passed = 0;
static int g_failed = 0;
static int g_cur_failed = 0;

#define TEST_CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        g_cur_failed = 1; \
        return; \
    } \
} while (0)

#define RUN_TEST(fn) do { \
    g_cur_failed = 0; \
    fn(); \
    if (g_cur_failed == 0) { \
        g_passed++; \
        printf("  [PASS] %s\n", #fn); \
    } else { \
        g_failed++; \
    } \
} while (0)

/* ---- Physical SPI mock (models WEL clear, BUSY timeout, 1->0 NOR rule, 8 KiB FRAM) ---- */

typedef struct {
    uint32_t tick_ms;
    bool cs_nor_low;
    bool cs_fram_low;
    bool wdi_level;
    bool wdi_is_output;
    uint32_t wdi_toggles;
    uint32_t iwdg_kicks;

    uint8_t cmd;
    uint32_t addr;
    size_t pos;

    uint8_t nor_mem[16U * W25Q16_SECTOR_SIZE];
    uint8_t nor_sr1;
    uint8_t nor_busy_polls_left;
    bool nor_force_busy;
    bool nor_wel;

    uint8_t fram_mem[MB85RS64V_TOTAL_BYTES];
    bool fram_wel;

    char uart_buf[512];
    size_t uart_len;

    uint16_t adc_vref_raw;
    uint16_t adc_temp_raw;
    int32_t shunt_mv;
    bool shunt_supported;
} mock_ctx_t;

static void mock_reset(mock_ctx_t *m) {
    memset(m, 0, sizeof(*m));
    memset(m->nor_mem, 0xFF, sizeof(m->nor_mem));
    memset(m->fram_mem, 0xFF, sizeof(m->fram_mem));
    m->adc_vref_raw = 1504U;
    m->adc_temp_raw = 943U;
    m->shunt_supported = false;
}

static uint32_t mock_get_tick_ms(void *ctx) {
    mock_ctx_t *m = (mock_ctx_t *)ctx;
    m->tick_ms += 1U;
    return m->tick_ms;
}

static void mock_delay_ms(void *ctx, uint32_t ms) {
    ((mock_ctx_t *)ctx)->tick_ms += ms;
}

static void mock_gpio_set_output(void *ctx, uint8_t port, uint8_t pin_bit, bool is_output) {
    mock_ctx_t *m = (mock_ctx_t *)ctx;
    if (port == BOARD_PIN_WDI_PORT && pin_bit == BOARD_PIN_WDI_BIT) {
        m->wdi_is_output = is_output;
    }
}

static void mock_gpio_write(void *ctx, uint8_t port, uint8_t pin_bit, bool level) {
    mock_ctx_t *m = (mock_ctx_t *)ctx;
    if (port == BOARD_PIN_NOR_CS_PORT && pin_bit == BOARD_PIN_NOR_CS_BIT) {
        if (m->cs_nor_low && level) {
            if (m->cmd == W25Q16_CMD_PAGE_PROGRAM || m->cmd == W25Q16_CMD_SECTOR_ERASE) {
                m->nor_wel = false; /* WEL cleared on rising CS after PP/SE */
            }
            m->cmd = 0U;
            m->pos = 0U;
        }
        m->cs_nor_low = !level;
    } else if (port == BOARD_PIN_FRAM_CS_PORT && pin_bit == BOARD_PIN_FRAM_CS_BIT) {
        if (m->cs_fram_low && level) {
            if (m->cmd == MB85RS64V_CMD_WRITE) {
                m->fram_wel = false; /* WEL cleared on rising CS after WRITE */
            }
            m->cmd = 0U;
            m->pos = 0U;
        }
        m->cs_fram_low = !level;
    } else if (port == BOARD_PIN_WDI_PORT && pin_bit == BOARD_PIN_WDI_BIT) {
        if (m->wdi_is_output && level != m->wdi_level) {
            m->wdi_toggles++;
        }
        m->wdi_level = level;
    }
}

static bool mock_gpio_read(void *ctx, uint8_t port, uint8_t pin_bit) {
    mock_ctx_t *m = (mock_ctx_t *)ctx;
    if (port == BOARD_PIN_WDI_PORT && pin_bit == BOARD_PIN_WDI_BIT) {
        return m->wdi_level;
    }
    return false;
}

static hw_status_t mock_spi_nor(mock_ctx_t *m, const uint8_t *tx, uint8_t *rx, size_t len) {
    size_t i;
    for (i = 0U; i < len; i++) {
        uint8_t out = tx ? tx[i] : 0xFFU;
        uint8_t in = 0xFFU;

        if (m->pos == 0U) {
            m->cmd = out;
            m->addr = 0U;
            if (m->cmd == W25Q16_CMD_WRITE_ENABLE) {
                m->nor_wel = true;
            }
        } else if (m->cmd == W25Q16_CMD_JEDEC_ID) {
            if (m->pos == 1U) in = W25Q16_JEDEC_MFG;
            else if (m->pos == 2U) in = W25Q16_JEDEC_MEMTYPE;
            else if (m->pos == 3U) in = W25Q16_JEDEC_CAP;
        } else if (m->cmd == W25Q16_CMD_READ_SR1) {
            uint8_t sr = m->nor_sr1;
            if (m->nor_wel) sr |= W25Q16_SR1_WEL_MASK;
            if (m->nor_force_busy || m->nor_busy_polls_left > 0U) {
                if (m->nor_busy_polls_left > 0U) m->nor_busy_polls_left--;
                sr |= W25Q16_SR1_BUSY_MASK;
            }
            in = sr;
        } else if (m->cmd == W25Q16_CMD_READ_DATA || m->cmd == W25Q16_CMD_PAGE_PROGRAM || m->cmd == W25Q16_CMD_SECTOR_ERASE) {
            if (m->pos <= 3U) {
                m->addr = (m->addr << 8) | out;
                if (m->cmd == W25Q16_CMD_SECTOR_ERASE && m->pos == 3U && m->nor_wel) {
                    if (m->addr < sizeof(m->nor_mem)) {
                        memset(&m->nor_mem[m->addr], 0xFF, W25Q16_SECTOR_SIZE);
                    }
                    m->nor_busy_polls_left = 2U;
                }
            } else if (m->cmd == W25Q16_CMD_READ_DATA) {
                if (m->addr < sizeof(m->nor_mem)) {
                    in = m->nor_mem[m->addr++];
                }
            } else if (m->cmd == W25Q16_CMD_PAGE_PROGRAM && m->nor_wel) {
                if (m->addr < sizeof(m->nor_mem)) {
                    m->nor_mem[m->addr] &= out;
                    m->addr++;
                }
                m->nor_busy_polls_left = 1U;
            }
        }
        if (rx) rx[i] = in;
        m->pos++;
    }
    return HW_OK;
}

static hw_status_t mock_spi_fram(mock_ctx_t *m, const uint8_t *tx, uint8_t *rx, size_t len) {
    size_t i;
    for (i = 0U; i < len; i++) {
        uint8_t out = tx ? tx[i] : 0xFFU;
        uint8_t in = 0xFFU;

        if (m->pos == 0U) {
            m->cmd = out;
            m->addr = 0U;
            if (m->cmd == MB85RS64V_CMD_WREN) {
                m->fram_wel = true;
            }
        } else if (m->cmd == MB85RS64V_CMD_RDID) {
            if (m->pos == 1U) in = MB85RS64V_ID_BYTE0;
            else if (m->pos == 2U) in = MB85RS64V_ID_BYTE1;
            else if (m->pos == 3U) in = MB85RS64V_ID_BYTE2;
            else if (m->pos == 4U) in = MB85RS64V_ID_BYTE3;
        } else if (m->cmd == MB85RS64V_CMD_READ || m->cmd == MB85RS64V_CMD_WRITE) {
            if (m->pos <= 2U) {
                m->addr = (m->addr << 8) | out;
            } else if (m->cmd == MB85RS64V_CMD_READ) {
                if (m->addr < sizeof(m->fram_mem)) {
                    in = m->fram_mem[m->addr++];
                }
            } else if (m->cmd == MB85RS64V_CMD_WRITE && m->fram_wel) {
                if (m->addr < sizeof(m->fram_mem)) {
                    m->fram_mem[m->addr++] = out;
                }
            }
        }
        if (rx) rx[i] = in;
        m->pos++;
    }
    return HW_OK;
}

static hw_status_t mock_spi_transfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len) {
    mock_ctx_t *m = (mock_ctx_t *)ctx;
    if (m->cs_nor_low) return mock_spi_nor(m, tx, rx, len);
    if (m->cs_fram_low) return mock_spi_fram(m, tx, rx, len);
    return HW_ERR_BUS;
}

static hw_status_t mock_uart_write(void *ctx, const uint8_t *data, size_t len, uint32_t timeout_ms) {
    mock_ctx_t *m = (mock_ctx_t *)ctx;
    (void)timeout_ms;
    if ((m->uart_len + len) >= sizeof(m->uart_buf)) return HW_ERR_TIMEOUT;
    memcpy(&m->uart_buf[m->uart_len], data, len);
    m->uart_len += len;
    m->uart_buf[m->uart_len] = '\0';
    return HW_OK;
}

static hw_status_t mock_adc_vref(void *ctx, uint16_t *out_raw) {
    *out_raw = ((mock_ctx_t *)ctx)->adc_vref_raw;
    return HW_OK;
}

static hw_status_t mock_adc_temp(void *ctx, uint16_t *out_raw) {
    *out_raw = ((mock_ctx_t *)ctx)->adc_temp_raw;
    return HW_OK;
}

static hw_status_t mock_adc_shunt(void *ctx, int32_t *out_mv) {
    mock_ctx_t *m = (mock_ctx_t *)ctx;
    if (!m->shunt_supported) return HW_ERR_UNSUPPORTED;
    *out_mv = m->shunt_mv;
    return HW_OK;
}

static aegis_hw_ops_t make_mock_ops(mock_ctx_t *m) {
    aegis_hw_ops_t ops;
    memset(&ops, 0, sizeof(ops));
    ops.ctx = m;
    ops.get_tick_ms = mock_get_tick_ms;
    ops.delay_ms = mock_delay_ms;
    ops.gpio_write = mock_gpio_write;
    ops.gpio_read = mock_gpio_read;
    ops.gpio_set_output = mock_gpio_set_output;
    ops.spi_transfer = mock_spi_transfer;
    ops.uart_write = mock_uart_write;
    ops.adc_read_vrefint_raw = mock_adc_vref;
    ops.adc_read_temp_raw = mock_adc_temp;
    ops.adc_read_shunt_mv = mock_adc_shunt;
    return ops;
}

#if defined(AEGIS_BOARD_NUCLEO_L432KC)
static void test_nucleo_vcp_pin_profile(void) {
    TEST_CHECK(BOARD_UART_INSTANCE == 2U, "Nucleo profile selects USART2");
    TEST_CHECK(BOARD_PIN_UART_TX_PORT == BOARD_PORT_A && BOARD_PIN_UART_TX_BIT == 2U && BOARD_NUCLEO_UART_TX_NUM == 8U,
               "Nucleo VCP TX uses PA2");
    TEST_CHECK(BOARD_PIN_UART_RX_PORT == BOARD_PORT_A && BOARD_PIN_UART_RX_BIT == 15U && BOARD_NUCLEO_UART_RX_NUM == 26U,
               "Nucleo VCP RX uses PA15");
    TEST_CHECK(BOARD_PIN_SPI_SCK_PORT == BOARD_PORT_A && BOARD_PIN_SPI_SCK_BIT == 5U,
               "SPI1 SCK remains PA5");
    TEST_CHECK(BOARD_PIN_SPI_MISO_PORT == BOARD_PORT_A && BOARD_PIN_SPI_MISO_BIT == 6U,
               "SPI1 MISO remains PA6");
    TEST_CHECK(BOARD_PIN_SPI_MOSI_PORT == BOARD_PORT_A && BOARD_PIN_SPI_MOSI_BIT == 7U,
               "SPI1 MOSI remains PA7");
}
#endif

static void test_w25q16_wel_and_timeout(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    w25q16_t nor;
    uint8_t id[3] = { 0 };
    uint8_t unapproved[3] = { 0xEFU, 0x70U, 0x15U };
    uint8_t buf[16], rb[16];

    mock_reset(&m);
    m.nor_busy_polls_left = 3U; /* emulate NOR still busy after MCU-only reset */
    hw = make_mock_ops(&m);
    TEST_CHECK(w25q16_init(&nor, &hw, BOARD_PIN_NOR_CS_PORT, BOARD_PIN_NOR_CS_BIT) == HW_OK, "init");
    TEST_CHECK(m.tick_ms >= W25Q16_TPUW_MIN_MS, "post-power-up write inhibit must elapse");
    TEST_CHECK(m.nor_busy_polls_left == 0U, "init must wait for a pre-existing NOR operation");
    TEST_CHECK(w25q16_read_jedec_id(&nor, id) == HW_OK, "read jedec");
    TEST_CHECK(w25q16_is_approved_jedec_id(id), "approved EF 40 15");
    TEST_CHECK(!w25q16_is_approved_jedec_id(unapproved), "reject unapproved EF 70 15");

    memset(buf, 0x5AU, sizeof(buf));
    TEST_CHECK(w25q16_page_program(&nor, 250U, buf, 16U) == HW_ERR_INVALID, "reject cross-page");
    TEST_CHECK(w25q16_sector_erase(&nor, 0x0100U) == HW_ERR_INVALID, "reject unaligned erase");

    TEST_CHECK(w25q16_sector_erase(&nor, 0x1000U) == HW_OK, "erase");
    TEST_CHECK(!m.nor_wel, "WEL cleared after erase");
    TEST_CHECK(w25q16_page_program(&nor, 0x1000U, buf, sizeof(buf)) == HW_OK, "program");
    TEST_CHECK(!m.nor_wel, "WEL cleared after program");
    TEST_CHECK(w25q16_read(&nor, 0x1000U, rb, sizeof(rb)) == HW_OK, "readback");
    TEST_CHECK(memcmp(buf, rb, sizeof(buf)) == 0, "data matches");

    /* Verify busy wait times out cleanly (no infinite loop, no WDI toggle) */
    m.nor_force_busy = true;
    TEST_CHECK(w25q16_wait_ready(&nor, 5U) == HW_ERR_TIMEOUT, "busy timeout");
    TEST_CHECK(m.wdi_toggles == 0U, "driver must NOT feed watchdog");
}

static void test_watchdog_first_health_kick_is_falling_edge(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    aegis_watchdog_t wd;

    mock_reset(&m);
    hw = make_mock_ops(&m);
    aegis_watchdog_init(&wd, &hw, BOARD_PIN_WDI_PORT, BOARD_PIN_WDI_BIT, false);
    TEST_CHECK(!m.wdi_is_output, "MCU PB1/WDI pin stays Hi-Z during early startup");
    aegis_watchdog_kick(&wd);
    TEST_CHECK(m.wdi_toggles == 0U, "kick ignored while MCU pin is Hi-Z");

    aegis_watchdog_enable_output(&wd);
    TEST_CHECK(m.wdi_is_output, "PB1/WDI enabled");
    TEST_CHECK(m.wdi_level, "WDI output starts high so first service edge is falling");
    aegis_watchdog_kick(&wd);
    TEST_CHECK(!m.wdi_level, "first successful health kick must pull WDI low");
    TEST_CHECK(m.wdi_toggles == 1U, "first service must create one falling edge");
}

static void test_engine_over_physical_backend_end_to_end(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    w25q16_t nor;
    mb85rs64v_t fram;
    aegis_phys_hal_t phal;
    aegis_storage_t storage;
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;

    mock_reset(&m);
    hw = make_mock_ops(&m);
    TEST_CHECK(w25q16_init(&nor, &hw, BOARD_PIN_NOR_CS_PORT, BOARD_PIN_NOR_CS_BIT) == HW_OK, "nor init");
    TEST_CHECK(mb85rs64v_init(&fram, &hw, BOARD_PIN_FRAM_CS_PORT, BOARD_PIN_FRAM_CS_BIT) == HW_OK, "fram init");
    aegis_phys_hal_init(&phal, &nor, &fram);
    aegis_phys_hal_bind_storage(&phal, &storage);

    /* Factory provision on physical mock (unlock Golden Core block 0 temporarily) */
    phal.golden_write_unlocked = true;
    TEST_CHECK(aegis_engine_factory_init_storage(&eng, AEGIS_MODE_AEGISMEM, &storage) == AEGIS_OK, "factory init");
    phal.golden_write_unlocked = false;

    uint32_t g_crc = aegis_engine_default_golden_crc();
    TEST_CHECK(g_crc == eng.golden_ref_crc, "normal boot golden CRC matches factory image");
    TEST_CHECK(aegis_engine_cold_boot_storage(&eng, AEGIS_MODE_AEGISMEM, &storage,
                                               g_crc ^ 1U) == AEGIS_ERR_CRC_MISMATCH,
               "cold boot rejects Golden block CRC mismatch");
    TEST_CHECK(aegis_engine_cold_boot_storage(&eng, AEGIS_MODE_AEGISMEM, &storage,
                                               g_crc) == AEGIS_OK,
               "cold boot accepts verified Golden block");
    uint8_t orig_active = eng.map.tasks[0].active_block;

    /* Inject unrecoverable multi-byte corruption into Task 0 active block inside physical NOR mock */
    m.nor_mem[(uint32_t)orig_active * W25Q16_SECTOR_SIZE + 0U] ^= 0xFFU;
    m.nor_mem[(uint32_t)orig_active * W25Q16_SECTOR_SIZE + 1U] ^= 0xFFU;
    m.nor_mem[(uint32_t)orig_active * W25Q16_SECTOR_SIZE + 16U] ^= 0xFFU;

    /* Cold boot a brand-new AEGIS_TARGET_NO_SIM engine over the SAME physical mock NOR+FRAM */
    TEST_CHECK(aegis_engine_cold_boot_storage(&eng, AEGIS_MODE_AEGISMEM, &storage, g_crc) == AEGIS_ERR_RECOVERY_PENDING, "cold boot completes one bounded recovery transaction");
    TEST_CHECK(eng.metrics.relocations_succeeded == 1U, "task 0 relocated from backup");
    TEST_CHECK(eng.map.tasks[0].active_block != orig_active, "moved off bad sector");
    TEST_CHECK(eng.map.block_state[orig_active] == BLOCK_DEAD, "bad sector quarantined");

    /* Subsequent tick must succeed cleanly with valid telemetry */
    TEST_CHECK(aegis_engine_tick(&eng, &pkt) == AEGIS_OK, "healthy tick");
    TEST_CHECK(aegis_verify_telemetry(&pkt), "telemetry CRC32C valid");
}

static void test_fram_rdid_supports_legacy_v_and_active_t(void) {
    const uint8_t legacy_v[4] = { 0x04U, 0x7FU, 0x03U, 0x02U };
    const uint8_t active_t[4] = { 0x04U, 0x7FU, 0x23U, 0x03U };
    const uint8_t wrong_density[4] = { 0x04U, 0x7FU, 0x22U, 0x03U };
    TEST_CHECK(mb85rs64v_is_supported_id(legacy_v), "legacy MB85RS64V RDID accepted");
    TEST_CHECK(mb85rs64v_is_supported_id(active_t), "active MB85RS64T RDID accepted");
    TEST_CHECK(!mb85rs64v_is_supported_id(wrong_density), "unknown FRAM RDID rejected");
    TEST_CHECK(!mb85rs64v_is_supported_id(NULL), "null FRAM RDID rejected");
}

static void test_uart_na_and_golden_core(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    uint8_t nor_id[3] = { 0xEFU, 0x40U, 0x15U };
    uint8_t fram_id[4] = { 0x04U, 0x7FU, 0x03U, 0x02U };

    mock_reset(&m);
    hw = make_mock_ops(&m);
    TEST_CHECK(uart_diag_print_status_banner(&hw, nor_id, fram_id, false, 0, 0U, 0x04U) == HW_OK, "banner");
    TEST_CHECK(strstr(m.uart_buf, "VDD (mV hex) : NA") != NULL, "VDD reported NA");
    TEST_CHECK(strstr(m.uart_buf, "MCU DIE dC   : NA") != NULL, "temp reported NA");
    TEST_CHECK(strstr(m.uart_buf, "CURRENT (mA) : NA") != NULL, "current reported NA");

    TEST_CHECK(aegis_golden_core_header_valid(), "golden core header valid");
    TEST_CHECK(aegis_golden_core_compute_crc() != 0U, "golden core CRC nonzero");
}

static void test_journal_wire_rejects_bad_version_and_marker(void) {
    uint8_t wire[AEGIS_JOURNAL_WIRE_BYTES];
    aegis_fault_map_t map;
    aegis_fault_map_t decoded;
    uint8_t t;

    memset(&map, 0, sizeof(map));
    map.magic = AEGIS_FAULT_MAP_MAGIC;
    map.seq_num = 7U;
    map.phase = 1U;
    map.sys_state = SYS_NORMAL;
    map.block_state[0] = BLOCK_GOLDEN;
    for (t = 0U; t < AEGIS_MAX_TASKS; t++) {
        map.tasks[t].task_id = t;
        map.tasks[t].priority = (t < 2U) ? TASK_PRIO_CRITICAL : TASK_PRIO_OPTIONAL;
        map.tasks[t].active_block = (uint8_t)(1U + t);
        map.tasks[t].backup_block = (uint8_t)(5U + t);
        map.tasks[t].mode = TASK_NORMAL;
    }
    TEST_CHECK(aegis_journal_encode_wire(&map, wire) == AEGIS_OK, "encode");
    TEST_CHECK(aegis_journal_decode_wire(wire, &decoded) == AEGIS_OK, "decode");
    TEST_CHECK(decoded.seq_num == 7U, "seq preserved");

    /* Bad version rejected */
    wire[4] = 99U;
    TEST_CHECK(aegis_journal_decode_wire(wire, &decoded) == AEGIS_ERR_JOURNAL_CORRUPT, "reject bad version");
    wire[4] = AEGIS_JOURNAL_FORMAT_VERSION;

    /* The v2 commit marker occupies bytes 156..159; corrupt its first byte. */
    wire[188] ^= 0xFFU;
    TEST_CHECK(aegis_journal_decode_wire(wire, &decoded) == AEGIS_ERR_JOURNAL_CORRUPT,
               "reject corrupted commit marker");
}

static void test_spi_and_watchdog_timing_profiles(void) {
    TEST_CHECK(BOARD_SPI1_BR_BITS == 0U, "SPI1 uses the /2 baud prescaler");
    TEST_CHECK(BOARD_SPI1_SCK_HZ == AEGIS_TIMING_SPI_CLOCK_HZ,
               "firmware SPI1 clock and simulation timing model agree");
    TEST_CHECK(BOARD_SPI1_SCK_HZ <= 10000000U,
               "SPI1 clock remains within MB85RS64T maximum frequency");
    TEST_CHECK(BOARD_SPI1_SCK_HZ <= 133000000U,
               "SPI1 clock remains within W25Q16RV maximum frequency");
    TEST_CHECK(BOARD_EXTERNAL_WATCHDOG_TIMEOUT_MIN_MS <
               BOARD_EXTERNAL_WATCHDOG_TIMEOUT_MS &&
               BOARD_EXTERNAL_WATCHDOG_TIMEOUT_MS <
               BOARD_EXTERNAL_WATCHDOG_TIMEOUT_MAX_MS,
               "TPS3828 watchdog min/nominal/max timing bounds are ordered");
    TEST_CHECK(BOARD_EXTERNAL_RESET_DELAY_MIN_MS <
               BOARD_EXTERNAL_RESET_DELAY_MS &&
               BOARD_EXTERNAL_RESET_DELAY_MS <
               BOARD_EXTERNAL_RESET_DELAY_MAX_MS,
               "TPS3828 reset-delay min/nominal/max timing bounds are ordered");
}

static void test_health_policy_allows_bounded_recovery_progress(void) {
    aegis_fault_map_t before = {0};
    aegis_fault_map_t after = {0};

    before.sys_state = SYS_RELOCATING;
    after = before;
    after.block_state[6] = BLOCK_DEAD;
    after.fail_count[6] = 1U;
    TEST_CHECK(aegis_health_cycle_may_service_watchdog(AEGIS_ERR_RECOVERY_PENDING,
                                                        SYS_RELOCATING, &before, &after),
               "service WDI after durable spare quarantine");
    after = before;
    after.sys_state = SYS_DEGRADED;
    TEST_CHECK(aegis_health_cycle_may_service_watchdog(AEGIS_ERR_RECOVERY_PENDING,
                                                        SYS_DEGRADED, &before, &after),
               "service WDI after a durable transition to degraded mode");
    after = before;
    after.sys_state = SYS_CRASHED;
    TEST_CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_ERR_RECOVERY_PENDING,
                                                         SYS_CRASHED, &before, &after),
               "never service WDI in crashed state");
    TEST_CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_ERR_CRITICAL_CRASH,
                                                         SYS_CRASHED, NULL, NULL),
               "critical integrity loss must never service WDI");
    after = before;
    after.sys_state = SYS_FAIL_CLOSED;
    TEST_CHECK(aegis_health_cycle_may_service_watchdog(AEGIS_ERR_RECOVERY_PENDING,
                                                        SYS_FAIL_CLOSED, &before, &after),
               "service WDI after durable transition into fail-closed diagnostics");
    after = before;
    TEST_CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_ERR_RECOVERY_PENDING,
                                                         SYS_RELOCATING, &before, &after),
               "withhold WDI when pending repeats without logical progress");
    TEST_CHECK(aegis_boot_result_is_usable(AEGIS_ERR_RECOVERY_PENDING),
               "continue into main loop after bounded boot recovery");
}

int main(void) {
    printf("=== AegisMem STM32L432 Target-Integration Host Tests (Packages A-G) ===\n");
#if defined(AEGIS_BOARD_NUCLEO_L432KC)
    RUN_TEST(test_nucleo_vcp_pin_profile);
#endif
    RUN_TEST(test_spi_and_watchdog_timing_profiles);
    RUN_TEST(test_w25q16_wel_and_timeout);
    RUN_TEST(test_watchdog_first_health_kick_is_falling_edge);
    RUN_TEST(test_engine_over_physical_backend_end_to_end);
    RUN_TEST(test_fram_rdid_supports_legacy_v_and_active_t);
    RUN_TEST(test_uart_na_and_golden_core);
    RUN_TEST(test_journal_wire_rejects_bad_version_and_marker);
    RUN_TEST(test_health_policy_allows_bounded_recovery_progress);
    printf("Summary: %d passed, %d failed\n", g_passed, g_failed);
    return (g_failed == 0) ? 0 : 1;
}
