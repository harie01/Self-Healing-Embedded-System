#include <stdio.h>
#include <string.h>

#include "board_pins.h"
#include "w25q16rv.h"
#include "mb85rs64v.h"
#include "mb85rc64ta.h"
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

#define MOCK_NOR_BYTES ((size_t)(PHYS_NOR_BASE_SECTOR + \
    ((AEGIS_NUM_BLOCKS - 1U) * PHYS_NOR_SECTOR_STRIDE) + 1U) * W25Q16_SECTOR_SIZE)
static uint8_t g_mock_nor_mem[MOCK_NOR_BYTES];

typedef struct {
    uint32_t tick_ms;
    bool cs_nor_low;
    bool cs_fram_low;
    bool wdi_level;
    bool wdi_is_output;
    uint32_t wdi_toggles;
    uint32_t iwdg_kicks;
    uint32_t iwdg_init_calls;
    uint32_t iwdg_timeout_ms;
    uint32_t progress_calls;

    uint8_t cmd;
    uint32_t addr;
    size_t pos;

    uint8_t *nor_mem;
    uint8_t nor_sr1;
    uint8_t nor_busy_polls_left;
    bool nor_force_busy;
    bool nor_wel;
    bool nor_reset_enable;
    uint32_t nor_reset_count;

    uint8_t fram_mem[MB85RS64V_TOTAL_BYTES];
    bool fram_wel;
    uint8_t fram_sr;

    char uart_buf[2048];
    size_t uart_len;
    char uart_input[192];
    size_t uart_input_len;
    size_t uart_input_pos;

    uint16_t adc_vref_raw;
    uint16_t adc_temp_raw;
    int32_t shunt_mv;
    bool shunt_supported;
} mock_ctx_t;

static void mock_progress_checkpoint(void *ctx) {
    mock_ctx_t *mock = (mock_ctx_t *)ctx;
    if (mock != NULL) mock->progress_calls++;
}

static void mock_reset(mock_ctx_t *m) {
    memset(m, 0, sizeof(*m));
    m->nor_mem = g_mock_nor_mem;
    memset(m->nor_mem, 0xFF, MOCK_NOR_BYTES);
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

static uint64_t mock_get_time_us(void *ctx) {
    return (uint64_t)((mock_ctx_t *)ctx)->tick_ms * 1000ULL;
}

static void mock_delay_ms(void *ctx, uint32_t ms) {
    ((mock_ctx_t *)ctx)->tick_ms += ms;
}

static hw_status_t mock_iwdg_init(void *ctx, uint32_t timeout_ms) {
    mock_ctx_t *m = (mock_ctx_t *)ctx;
    m->iwdg_init_calls++;
    m->iwdg_timeout_ms = timeout_ms;
    return HW_OK;
}

static void mock_iwdg_refresh(void *ctx) {
    ((mock_ctx_t *)ctx)->iwdg_kicks++;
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
    } else if ((port == BOARD_PIN_FRAM_CS_PORT && pin_bit == BOARD_PIN_FRAM_CS_BIT)
#if defined(AEGIS_BOARD_B2M)
               || (port == BOARD_PIN_FRAM1_CS_PORT && pin_bit == BOARD_PIN_FRAM1_CS_BIT)
#endif
    ) {
        if (m->cs_fram_low && level) {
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
            } else if (m->cmd == W25Q16_CMD_ENABLE_RESET) {
                m->nor_reset_enable = true;
            } else if (m->cmd == W25Q16_CMD_RESET_DEVICE) {
                if (m->nor_reset_enable && !m->nor_force_busy && m->nor_busy_polls_left == 0U) {
                    m->nor_wel = false;
                    m->nor_reset_count++;
                }
                m->nor_reset_enable = false;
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
                    if (m->addr < MOCK_NOR_BYTES) {
                        memset(&m->nor_mem[m->addr], 0xFF, W25Q16_SECTOR_SIZE);
                    }
                    m->nor_busy_polls_left = 2U;
                }
            } else if (m->cmd == W25Q16_CMD_READ_DATA) {
                if (m->addr < MOCK_NOR_BYTES) {
                    in = m->nor_mem[m->addr++];
                }
            } else if (m->cmd == W25Q16_CMD_PAGE_PROGRAM && m->nor_wel) {
                if (m->addr < MOCK_NOR_BYTES) {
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
            } else if (m->cmd == MB85RS64V_CMD_WRDI) {
                m->fram_wel = false;
            }
        } else if (m->cmd == MB85RS64V_CMD_RDSR) {
            if (m->pos == 1U) in = (uint8_t)(m->fram_sr | (m->fram_wel ? MB85RS64V_SR_WEL_MASK : 0U));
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

#if defined(AEGIS_BOARD_B2M)
static hw_status_t mock_i2c_transfer(void *ctx, uint8_t address_7bit,
                                      const uint8_t *tx, size_t tx_len,
                                      uint8_t *rx, size_t rx_len, uint32_t timeout_ms) {
    mock_ctx_t *m = (mock_ctx_t *)ctx;
    (void)timeout_ms;
    if (m == NULL || address_7bit != MB85RC64TA_DEFAULT_ADDRESS ||
        tx == NULL || tx_len < 2U) return HW_ERR_INVALID;
    uint16_t address = (uint16_t)(((uint16_t)(tx[0] & 0x1FU) << 8U) | tx[1]);
    if (address >= MB85RC64TA_TOTAL_BYTES) return HW_ERR_INVALID;
    if (rx_len != 0U) {
        if (rx == NULL || tx_len != 2U ||
            rx_len > (size_t)(MB85RC64TA_TOTAL_BYTES - address)) return HW_ERR_INVALID;
        memcpy(rx, &m->fram_mem[address], rx_len);
        return HW_OK;
    }
    size_t write_len = tx_len - 2U;
    if (write_len == 0U ||
        write_len > (size_t)(MB85RC64TA_TOTAL_BYTES - address)) return HW_ERR_INVALID;
    memcpy(&m->fram_mem[address], &tx[2], write_len);
    return HW_OK;
}

#endif

static int mock_uart_read_byte(void *ctx, uint8_t *out_byte) {
    mock_ctx_t *m = (mock_ctx_t *)ctx;
    if (m == NULL || out_byte == NULL || m->uart_input_pos >= m->uart_input_len) return 0;
    *out_byte = (uint8_t)m->uart_input[m->uart_input_pos++];
    return 1;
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
    ops.get_time_us = mock_get_time_us;
    ops.delay_ms = mock_delay_ms;
    ops.iwdg_init = mock_iwdg_init;
    ops.iwdg_refresh = mock_iwdg_refresh;
    ops.gpio_write = mock_gpio_write;
    ops.gpio_read = mock_gpio_read;
    ops.gpio_set_output = mock_gpio_set_output;
    ops.spi_transfer = mock_spi_transfer;
    ops.uart_write = mock_uart_write;
    ops.uart_read_byte = mock_uart_read_byte;
    ops.adc_read_vrefint_raw = mock_adc_vref;
    ops.adc_read_temp_raw = mock_adc_temp;
    ops.adc_read_shunt_mv = mock_adc_shunt;
    return ops;
}

 #if defined(AEGIS_BOARD_NUCLEO_L432KC) && !defined(AEGIS_BOARD_B2M)
static void test_nucleo_vcp_pin_profile(void) {
    TEST_CHECK(BOARD_UART_INSTANCE == 2U, "Nucleo profile selects USART2");
    TEST_CHECK(BOARD_PIN_UART_TX_PORT == BOARD_PORT_A && BOARD_PIN_UART_TX_BIT == 2U && BOARD_NUCLEO_UART_TX_NUM == 8U,
               "Nucleo VCP TX uses PA2");
    TEST_CHECK(BOARD_PIN_UART_RX_PORT == BOARD_PORT_A && BOARD_PIN_UART_RX_BIT == 15U && BOARD_NUCLEO_UART_RX_NUM == 26U,
               "Nucleo VCP RX uses PA15");
    TEST_CHECK(BOARD_PIN_SPI_SCK_NUM == 26U && BOARD_PIN_SPI_MISO_NUM == 27U &&
               BOARD_PIN_SPI_MOSI_NUM == 28U,
               "NUCLEO SPI1 package pins are PB3/PB4/PB5 (26/27/28)");
    TEST_CHECK(BOARD_PIN_SPI_SCK_PORT == BOARD_PORT_B && BOARD_PIN_SPI_SCK_BIT == 3U,
               "NUCLEO carrier SPI1 SCK uses PB3 / D13 / CN4-15");
    TEST_CHECK(BOARD_PIN_SPI_MISO_PORT == BOARD_PORT_B && BOARD_PIN_SPI_MISO_BIT == 4U,
               "NUCLEO carrier SPI1 MISO uses PB4 / D12 / CN3-15");
    TEST_CHECK(BOARD_PIN_SPI_MOSI_PORT == BOARD_PORT_B && BOARD_PIN_SPI_MOSI_BIT == 5U,
               "NUCLEO carrier SPI1 MOSI uses PB5 / D11 / CN3-14");
    TEST_CHECK(BOARD_NUCLEO_SPI_SB16_MUST_BE_OPEN == 0U && BOARD_NUCLEO_SPI_SB18_MUST_BE_OPEN == 0U,
               "NUCLEO SPI no longer requires SB16/SB18 solder-bridge changes");
    TEST_CHECK(BOARD_NUCLEO_SPI_SCK_LED_SB15_SHARED == 1U,
               "NUCLEO PB3/D13 SCK shares the LD3 LED bridge SB15");
}
#endif

static void test_w25q16_wel_and_timeout(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    w25q16_t nor;
    uint8_t id[3] = { 0 };
    uint8_t selected_mpn_id[3] = { 0xEFU, 0x70U, 0x15U };
    uint8_t wrong_q_variant_id[3] = { 0xEFU, 0x40U, 0x15U };
    uint8_t buf[16], rb[16];

    mock_reset(&m);
    m.nor_busy_polls_left = 3U; /* emulate NOR still busy after MCU-only reset */
    hw = make_mock_ops(&m);
    TEST_CHECK(w25q16_init(&nor, &hw, BOARD_PIN_NOR_CS_PORT, BOARD_PIN_NOR_CS_BIT) == HW_OK, "init");
    TEST_CHECK(m.tick_ms >= W25Q16_TPUW_MIN_MS, "post-power-up write inhibit must elapse");
    TEST_CHECK(m.nor_busy_polls_left == 0U, "init must wait for a pre-existing NOR operation");
    TEST_CHECK(m.nor_reset_count == 1U, "NOR init sends the required 66h/99h reset sequence");
    TEST_CHECK(w25q16_read_jedec_id(&nor, id) == HW_OK, "read jedec");
    TEST_CHECK(w25q16_is_approved_jedec_id(id), "mock selected MPN EF 70 15");
    TEST_CHECK(w25q16_is_approved_jedec_id(selected_mpn_id), "approve selected W25Q16RVCNJM EF 70 15");
    TEST_CHECK(!w25q16_is_approved_jedec_id(wrong_q_variant_id), "reject Q-option EF 40 15 for selected MPN");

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

static void test_nor_init_rejects_protected_array(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    w25q16_t nor;
    mock_reset(&m);
    m.nor_sr1 = W25Q16_SR1_BP_MASK;
    hw = make_mock_ops(&m);
    TEST_CHECK(w25q16_init(&nor, &hw, BOARD_PIN_NOR_CS_PORT, BOARD_PIN_NOR_CS_BIT) == HW_ERR_UNSUPPORTED,
               "NOR init refuses a nonzero block-protection configuration");
    TEST_CHECK(m.nor_reset_count == 1U, "NOR reset is issued before protection validation");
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
    TEST_CHECK(!m.wdi_level, "first successful health kick must finish WDI low");
    TEST_CHECK(m.wdi_toggles == 1U, "first service must create a falling edge");
    aegis_watchdog_kick(&wd);
    TEST_CHECK(!m.wdi_level, "every health kick must finish with WDI low");
    TEST_CHECK(m.wdi_toggles == 3U, "second service must also create a falling edge, not only a rising edge");
}

static void test_internal_watchdog_uses_shorter_independent_timeout(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    aegis_watchdog_t wd;
    mock_reset(&m);
    hw = make_mock_ops(&m);
    aegis_watchdog_init(&wd, &hw, BOARD_PIN_WDI_PORT, BOARD_PIN_WDI_BIT, true);
    TEST_CHECK(m.iwdg_init_calls == 1U, "independent watchdog must be started when enabled");
    TEST_CHECK(m.iwdg_timeout_ms == BOARD_INTERNAL_WATCHDOG_TIMEOUT_MS &&
               m.iwdg_timeout_ms == 400U,
               "internal IWDG uses the separately bounded 400 ms timeout");
    aegis_watchdog_enable_output(&wd);
    aegis_watchdog_kick(&wd);
    TEST_CHECK(m.iwdg_kicks == 1U, "IWDG refresh is coupled to the same health-approved WDI kick");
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
    aegis_phys_hal_set_progress_callback(&phal, mock_progress_checkpoint, &m);
    aegis_phys_hal_bind_storage(&phal, &storage);

    /* Factory provisioning must recover from an arbitrary FRAM power-on pattern. */
    memset(m.fram_mem, 0x00, sizeof(m.fram_mem));
    TEST_CHECK(aegis_phys_hal_factory_reset_journal(&phal) == AEGIS_OK,
               "factory image resets non-erased FRAM journal slots");
    for (uint8_t slot = 0U; slot < AEGIS_FRAM_SLOTS; ++slot) {
        uint8_t blank[AEGIS_JOURNAL_WIRE_BYTES];
        TEST_CHECK(aegis_phys_hal_journal_read(&phal, slot, blank, sizeof(blank)) == AEGIS_OK,
                   "read back factory-cleared journal slot");
        for (size_t i = 0U; i < sizeof(blank); ++i) {
            TEST_CHECK(blank[i] == 0xFFU, "factory reset leaves every journal byte erased");
        }
    }
    /* Factory provision on physical mock (unlock Golden Core block 0 temporarily). */
    phal.golden_write_unlocked = true;
    TEST_CHECK(aegis_engine_factory_init_storage(&eng, AEGIS_MODE_AEGISMEM, &storage) == AEGIS_OK, "factory init");
    TEST_CHECK(m.progress_calls > 0U,
               "physical storage emits progress checkpoints after verified milestones");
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
    uint32_t active_addr = (uint32_t)orig_active * PHYS_NOR_SECTOR_STRIDE * W25Q16_SECTOR_SIZE;
    m.nor_mem[active_addr + 0U] ^= 0xFFU;
    m.nor_mem[active_addr + 1U] ^= 0xFFU;
    m.nor_mem[active_addr + 16U] ^= 0xFFU;

    /* Cold boot a brand-new AEGIS_TARGET_NO_SIM engine over the SAME physical mock NOR+FRAM */
    TEST_CHECK(aegis_engine_cold_boot_storage(&eng, AEGIS_MODE_AEGISMEM, &storage, g_crc) == AEGIS_ERR_RECOVERY_PENDING, "cold boot completes one bounded recovery transaction");
    TEST_CHECK(eng.metrics.relocations_succeeded == 1U, "task 0 relocated from backup");
    TEST_CHECK(eng.map.tasks[0].active_block != orig_active, "moved off bad sector");
    TEST_CHECK(eng.map.block_state[orig_active] == BLOCK_DEAD, "bad sector quarantined");

    /* Subsequent tick must succeed cleanly with valid telemetry */
    TEST_CHECK(aegis_engine_tick(&eng, &pkt) == AEGIS_OK, "healthy tick");
    TEST_CHECK(aegis_verify_telemetry(&pkt), "telemetry CRC32C valid");
}

static void test_fram_status_protection_and_wel(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    mb85rs64v_t fram;
    uint8_t status = 0U;
    uint8_t byte = 0xA5U;

    mock_reset(&m);
    hw = make_mock_ops(&m);
    TEST_CHECK(mb85rs64v_init(&fram, &hw, BOARD_PIN_FRAM_CS_PORT, BOARD_PIN_FRAM_CS_BIT) == HW_OK,
               "FRAM init accepts unprotected array");
    TEST_CHECK(mb85rs64v_read_status(&fram, &status) == HW_OK && status == 0U,
               "FRAM status register reads back clean protection state");
    TEST_CHECK(mb85rs64v_write_enable(&fram) == HW_OK,
               "FRAM WREN must be verified through WEL status bit");
    TEST_CHECK(m.fram_wel, "FRAM WEL is set after WREN");
    TEST_CHECK(mb85rs64v_write(&fram, 0U, &byte, 1U) == HW_OK,
               "FRAM write succeeds and is followed by WRDI");
    TEST_CHECK(!m.fram_wel, "FRAM WEL is cleared after write transaction");

    mock_reset(&m);
    m.fram_sr = MB85RS64V_SR_BP_MASK;
    hw = make_mock_ops(&m);
    TEST_CHECK(mb85rs64v_init(&fram, &hw, BOARD_PIN_FRAM_CS_PORT, BOARD_PIN_FRAM_CS_BIT) == HW_ERR_UNSUPPORTED,
               "FRAM init rejects a protected memory array");
}

#if defined(AEGIS_BOARD_B2M)
static void test_b2m_wear_initialization_rejects_arbitrary_corruption(void) {
    const uint16_t wear_slot0 = 0x0500U;
    mock_ctx_t m0, m1, m2;
    aegis_hw_ops_t hw0, hw1, hw2;
    mb85rs64v_t r0 = {0}, r1 = {0};
    mb85rc64ta_t r2 = {0};
    aegis_phys_hal_t phal = {0};

    mock_reset(&m0);
    mock_reset(&m1);
    mock_reset(&m2);
    hw0 = make_mock_ops(&m0);
    hw0.spi3_transfer = mock_spi_transfer;
    hw1 = make_mock_ops(&m1);
    hw2 = make_mock_ops(&m2);
    hw2.i2c_transfer = mock_i2c_transfer;
    r0.hw = &hw0;
    r0.cs_port = BOARD_PIN_FRAM_CS_PORT;
    r0.cs_bit = BOARD_PIN_FRAM_CS_BIT;
    r0.use_spi3 = true;
    r1.hw = &hw1;
    r1.cs_port = BOARD_PIN_FRAM1_CS_PORT;
    r1.cs_bit = BOARD_PIN_FRAM1_CS_BIT;
    r1.use_spi3 = false;
    TEST_CHECK(mb85rc64ta_init(&r2, &hw2, MB85RC64TA_DEFAULT_ADDRESS) == HW_OK,
               "initialise R2 I2C FRAM mock");
    aegis_phys_hal_init_3domain(&phal, NULL, &r0, &r1, &r2);
    TEST_CHECK(aegis_phys_hal_factory_reset_journal(&phal) == AEGIS_OK,
               "all-blank three-device wear metadata may be provisioned");

    mock_reset(&m0);
    mock_reset(&m1);
    mock_reset(&m2);
    hw0 = make_mock_ops(&m0);
    hw0.spi3_transfer = mock_spi_transfer;
    hw1 = make_mock_ops(&m1);
    hw2 = make_mock_ops(&m2);
    hw2.i2c_transfer = mock_i2c_transfer;
    r0.hw = &hw0;
    r0.cs_port = BOARD_PIN_FRAM_CS_PORT;
    r0.cs_bit = BOARD_PIN_FRAM_CS_BIT;
    r0.use_spi3 = true;
    r1.hw = &hw1;
    r1.cs_port = BOARD_PIN_FRAM1_CS_PORT;
    r1.cs_bit = BOARD_PIN_FRAM1_CS_BIT;
    r1.use_spi3 = false;
    TEST_CHECK(mb85rc64ta_init(&r2, &hw2, MB85RC64TA_DEFAULT_ADDRESS) == HW_OK,
               "reinitialise R2 I2C FRAM mock");
    m2.fram_mem[wear_slot0 + 9U] = 0xA5U;
    aegis_phys_hal_init_3domain(&phal, NULL, &r0, &r1, &r2);
    TEST_CHECK(aegis_phys_hal_factory_reset_journal(&phal) == AEGIS_ERR_JOURNAL_CORRUPT,
               "arbitrary corrupt wear bytes must fail closed without resetting counters");
    TEST_CHECK(m0.fram_mem[wear_slot0] == 0xFFU && m1.fram_mem[wear_slot0] == 0xFFU &&
               m2.fram_mem[wear_slot0 + 9U] == 0xA5U,
               "failed initialisation must leave all wear metadata untouched");
}

static void test_b2m_three_domain_quorum_truth_table(void) {
    for (uint8_t mask = 0U; mask < 8U; ++mask) {
        const bool r0_ok = (mask & 0x01U) != 0U;
        const bool r1_ok = (mask & 0x02U) != 0U;
        const bool r2_ok = (mask & 0x04U) != 0U;
        const uint8_t expected = (uint8_t)((r0_ok ? 1U : 0U) +
                                           (r1_ok ? 1U : 0U) +
                                           (r2_ok ? 1U : 0U));
        TEST_CHECK(aegis_phys_hal_three_domain_count(r0_ok, r1_ok, r2_ok) == expected,
                   "B2-M FRAM domain count matches each of the eight health states");
        TEST_CHECK(aegis_phys_hal_three_domain_quorum_ready(r0_ok, r1_ok, r2_ok) == (expected >= 2U),
                   "B2-M journal quorum is ready if and only if at least two domains are healthy");
    }
}

static void test_b2m_pin_profile(void) {
    TEST_CHECK(BOARD_PIN_SPI_SCK_PORT == BOARD_PORT_B && BOARD_PIN_SPI_SCK_BIT == 3U &&
               BOARD_PIN_SPI_MISO_PORT == BOARD_PORT_B && BOARD_PIN_SPI_MISO_BIT == 4U &&
               BOARD_PIN_SPI_MOSI_PORT == BOARD_PORT_B && BOARD_PIN_SPI_MOSI_BIT == 5U,
               "B2-M R0 is routed on SPI3 PB3/PB4/PB5");
    TEST_CHECK(BOARD_PIN_SPI1_PORT == BOARD_PORT_A && BOARD_PIN_SPI1_SCK_BIT == 5U &&
               BOARD_PIN_SPI1_MISO_BIT == 6U && BOARD_PIN_SPI1_MOSI_BIT == 7U,
               "B2-M NOR and R1 use SPI1 PA5/PA6/PA7");
    TEST_CHECK(BOARD_PIN_FRAM1_CS_PORT == BOARD_PORT_A && BOARD_PIN_FRAM1_CS_BIT == 8U,
               "B2-M R1 has a dedicated chip-select");
    TEST_CHECK(BOARD_PIN_I2C_SCL_PORT == BOARD_PORT_B && BOARD_PIN_I2C_SCL_BIT == 6U &&
               BOARD_PIN_I2C_SDA_PORT == BOARD_PORT_B && BOARD_PIN_I2C_SDA_BIT == 7U,
               "B2-M R2 is routed on I2C1 PB6/PB7");
    TEST_CHECK(BOARD_NUCLEO_SPI_SCK_LED_SB15_SHARED == 1U &&
               BOARD_NUCLEO_SPI_SB16_MUST_BE_OPEN == 1U &&
               BOARD_NUCLEO_SPI_SB18_MUST_BE_OPEN == 1U,
               "B2-M requires SB15/SB16/SB18 isolation configuration");
    TEST_CHECK(BOARD_SPI3_SCK_HZ == 2000000U && BOARD_I2C1_SCL_HZ == 100000U,
               "B2-M bus clocks match the documented conservative bring-up profile");
}

static void test_b2m_hal_maps_three_distinct_fram_devices(void) {
    w25q16_t nor = {0};
    mb85rs64v_t r0 = {0};
    mb85rs64v_t r1 = {0};
    mb85rc64ta_t r2 = {0};
    aegis_phys_hal_t phal = {0};

    aegis_phys_hal_init_3domain(&phal, &nor, &r0, &r1, &r2);
    TEST_CHECK(phal.three_domain, "B2-M physical HAL selects three-domain mode");
    TEST_CHECK(phal.fram == &r0 && phal.fram_spi1 == &r1 && phal.fram_i2c == &r2,
               "B2-M binds three distinct FRAM driver instances to SPI3, SPI1 and I2C1");
    TEST_CHECK(phal.nor == &nor, "B2-M keeps NOR on the primary SPI1 storage path");
}
#endif
#ifdef AEGIS_ENABLE_UART_DIAGNOSTICS
static void test_uart_poll_budget_is_bounded(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    aegis_engine_t eng = {0};
    aegis_phys_hal_t phal = {0};
    const size_t flood_len = 160U;

    mock_reset(&m);
    memset(m.uart_input, 'X', flood_len);
    m.uart_input[flood_len] = '\r';
    m.uart_input[flood_len + 1U] = '\n';
    m.uart_input_len = flood_len + 2U;
    hw = make_mock_ops(&m);

    TEST_CHECK(uart_diag_poll_command(&hw, &eng, &phal) == HW_OK,
               "UART poll handles a bounded RX batch");
    TEST_CHECK(m.uart_input_pos == 32U,
               "UART poll consumes no more than 32 bytes per main-loop pass");
    while (m.uart_input_pos < m.uart_input_len) {
        TEST_CHECK(uart_diag_poll_command(&hw, &eng, &phal) == HW_OK,
                   "UART poll drains subsequent bounded RX batches");
    }
    TEST_CHECK(strstr(m.uart_buf, "ERR command too long") != NULL,
               "overlong UART input is rejected without blocking the main loop");
}
#endif

#if defined(AEGIS_ENABLE_UART_DIAGNOSTICS) && !defined(AEGIS_ENABLE_UART_FAULT_INJECTION)
static void test_uart_read_only_diagnostics_commands(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    aegis_engine_t eng = {0};
    aegis_phys_hal_t phal = {0};
    const char commands[] =
        "HELP\r\n"
        "STATUS\r\n"
        "EVENTS JSON\r\n"
        "APP FILL 0 A5\r\n"
        "FAULT CLEAR\r\n";

    mock_reset(&m);
    memcpy(m.uart_input, commands, sizeof(commands) - 1U);
    m.uart_input_len = sizeof(commands) - 1U;
    hw = make_mock_ops(&m);

    while (m.uart_input_pos < m.uart_input_len) {
        TEST_CHECK(uart_diag_poll_command(&hw, &eng, &phal) == HW_OK,
                   "read-only UART diagnostics accept bounded command batches");
    }
    TEST_CHECK(strstr(m.uart_buf, "Commands: STATUS | EVENTS JSON") != NULL,
               "production HELP advertises only read-only commands");
    TEST_CHECK(strstr(m.uart_buf, "aegismem-fault-events-v1") != NULL,
               "production UART exports a versioned event stream");
    TEST_CHECK(strstr(m.uart_buf, "ERR unknown command") != NULL,
               "production UART rejects lab-only mutation commands");
    TEST_CHECK(strstr(m.uart_buf, "APP WRITE COMMITTED") == NULL &&
               strstr(m.uart_buf, "FAULT INJECTION CLEARED") == NULL,
               "production UART cannot write application data or alter fault injection");
}
#endif
#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
static void test_uart_app_record_and_fault_injection_commands(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    aegis_engine_t eng;
    aegis_phys_hal_t phal;
    aegis_storage_t storage;
    w25q16_t nor;
    mb85rs64v_t fram;
    uint8_t record[AEGIS_RECORD_BYTES];
    aegis_ecc_word_t baseline[AEGIS_BLOCK_WORDS];
    aegis_ecc_word_t injected[AEGIS_BLOCK_WORDS];
    uint32_t baseline_crc = 0U, injected_crc = 0U;
    const char commands[] = "APP FILL 0 A5\r\nAPP READ 0\r\nFAULT FLIP 3 2 3 1\r\nSTATUS\r\nEVENTS JSON\r\n";

    mock_reset(&m);
    memcpy(m.uart_input, commands, sizeof(commands) - 1U);
    m.uart_input_len = sizeof(commands) - 1U;
    hw = make_mock_ops(&m);
    TEST_CHECK(w25q16_init(&nor, &hw, BOARD_PIN_NOR_CS_PORT, BOARD_PIN_NOR_CS_BIT) == HW_OK,
               "NOR mock init");
    TEST_CHECK(mb85rs64v_init(&fram, &hw, BOARD_PIN_FRAM_CS_PORT, BOARD_PIN_FRAM_CS_BIT) == HW_OK,
               "FRAM mock init");
    aegis_phys_hal_init(&phal, &nor, &fram);
    aegis_phys_hal_bind_storage(&phal, &storage);
    TEST_CHECK(aegis_phys_hal_factory_reset_journal(&phal) == AEGIS_OK,
               "reset mock FRAM journal");
    phal.golden_write_unlocked = true;
    TEST_CHECK(aegis_engine_factory_init_storage(&eng, AEGIS_MODE_AEGISMEM, &storage) == AEGIS_OK,
               "provision physical mock storage");
    phal.golden_write_unlocked = false;

    while (m.uart_input_pos < m.uart_input_len) {
        TEST_CHECK(uart_diag_poll_command(&hw, &eng, &phal) == HW_OK,
                   "UART parser accepts bounded app and fault-injection command batches");
    }
    TEST_CHECK(aegis_engine_read_record(&eng, 0U, record) == AEGIS_OK,
               "application record remains readable after UART write");
    for (size_t i = 0U; i < sizeof(record); ++i) {
        TEST_CHECK(record[i] == 0xA5U, "APP FILL commits all 256 bytes");
    }
    TEST_CHECK(phal.fault_injection.enabled && phal.fault_injection.block_id == 3U &&
               phal.fault_injection.word_index == 2U &&
               phal.fault_injection.data_xor_mask == 3ULL &&
               phal.fault_injection.data_reads_remaining == 1U,
               "FAULT FLIP arms the physical read-path injection state");
    TEST_CHECK(aegis_phys_hal_read_block(&phal, 3U, baseline, &baseline_crc) == AEGIS_OK,
               "read baseline block outside injected storage adapter");
    TEST_CHECK(storage.ops->read_block(storage.ctx, 3U, injected, &injected_crc) == AEGIS_OK,
               "read block through injected storage adapter");
    TEST_CHECK(injected[2].data == (baseline[2].data ^ 3ULL) &&
               injected[2].ecc == baseline[2].ecc,
               "UART fault injection flips data before SECDED verification");
    TEST_CHECK(!phal.fault_injection.enabled || phal.fault_injection.data_reads_remaining == 0U,
               "one-shot injection clears after its configured read");
    TEST_CHECK(strstr(m.uart_buf, "APP WRITE COMMITTED") != NULL &&
               strstr(m.uart_buf, "APP[0] first16") != NULL &&
               strstr(m.uart_buf, "aegismem-fault-events-v1") != NULL,
               "UART reports app results and exposes machine-readable event export");
}
#endif

static void test_golden_core_header_is_read_from_flash(void) {
    TEST_CHECK(aegis_golden_core_header_valid(), "Golden Core header fields validate");
    TEST_CHECK(aegis_golden_core_compute_crc() == 0x35B23603U,
               "Golden Core payload CRC remains the expected CRC32C");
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
    uint8_t nor_id[3] = { 0xEFU, 0x70U, 0x15U };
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

static void test_legacy_journal_read_rejects_missing_fram(void) {
    aegis_phys_hal_t phal = {0};
    uint8_t wire[AEGIS_JOURNAL_WIRE_BYTES] = {0};
    TEST_CHECK(aegis_phys_hal_journal_read(&phal, 0U, wire, sizeof(wire)) ==
                   AEGIS_ERR_INVALID_ARG,
               "legacy journal read must reject a missing FRAM handle without dereferencing null");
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

static void test_dwt_cycle_counter_host_stub_is_safe(void) {
    TEST_CHECK(!stm32l432_cycle_counter_init(),
               "host backend reports that the Cortex-M DWT counter is unavailable");
    TEST_CHECK(stm32l432_cycle_count() == 0U,
               "host backend returns a deterministic zero cycle count");
}

static void test_uart_fault_event_json_export(void) {
    mock_ctx_t m;
    aegis_hw_ops_t hw;
    aegis_fault_event_t event = {0};
    mock_reset(&m);
    hw = make_mock_ops(&m);
    event.sequence = 7U;
    event.timestamp_ms = 1234U;
    event.fault_type = 2U;
    event.task_id = 1U;
    event.block_id = 9U;
    event.evidence = 128U;
    event.confidence = 2U;
    event.outcome = 1U;
    event.gate_evidence_mask = 529U;
    TEST_CHECK(uart_diag_print_fault_event_json(&hw, &event) == HW_OK,
               "export a structured fault event over UART");
    TEST_CHECK(strcmp(m.uart_buf,
        "{\"sequence\":7,\"timestamp_ms\":1234,\"fault_type\":2,"
        "\"task_id\":1,\"block_id\":9,\"evidence\":128,"
        "\"confidence\":2,\"outcome\":1,\"gate_evidence_mask\":529}\r\n") == 0,
        "JSONL event export preserves every field and uses valid JSON syntax");
}
static void test_telemetry_on_change_and_heartbeat(void) {
    aegis_telemetry_policy_t policy = { { 0U }, 0U, false };
    aegis_telemetry_pkt_t pkt = { { 0U } };

    TEST_CHECK(uart_diag_telemetry_due(&policy, &pkt),
               "first valid telemetry state is transmitted");
    pkt.bytes[2] = 1U; /* Sequence-only change must not trigger a status frame. */
    TEST_CHECK(!uart_diag_telemetry_due(&policy, &pkt),
               "sequence-only change is suppressed");
    TEST_CHECK(!uart_diag_telemetry_due(&policy, &pkt),
               "unchanged state is suppressed at 500 ms");
    TEST_CHECK(!uart_diag_telemetry_due(&policy, &pkt),
               "unchanged state is suppressed at 750 ms");
    TEST_CHECK(uart_diag_telemetry_due(&policy, &pkt),
               "unchanged state emits a one-second heartbeat");

    pkt.bytes[4] = 1U;
    TEST_CHECK(uart_diag_telemetry_due(&policy, &pkt),
               "meaningful state change transmits immediately");
    TEST_CHECK(!uart_diag_telemetry_due(NULL, &pkt) &&
               !uart_diag_telemetry_due(&policy, NULL),
               "null policy or packet is rejected");
}

int main(void) {
    printf("=== AegisMem STM32L432 Target-Integration Host Tests (Packages A-G) ===\n");
#if defined(AEGIS_BOARD_NUCLEO_L432KC) && !defined(AEGIS_BOARD_B2M)
    RUN_TEST(test_nucleo_vcp_pin_profile);
#endif
    RUN_TEST(test_legacy_journal_read_rejects_missing_fram);
    RUN_TEST(test_spi_and_watchdog_timing_profiles);
    RUN_TEST(test_w25q16_wel_and_timeout);
    RUN_TEST(test_nor_init_rejects_protected_array);
    RUN_TEST(test_watchdog_first_health_kick_is_falling_edge);
    RUN_TEST(test_internal_watchdog_uses_shorter_independent_timeout);
    RUN_TEST(test_engine_over_physical_backend_end_to_end);
    RUN_TEST(test_fram_rdid_supports_legacy_v_and_active_t);
    RUN_TEST(test_fram_status_protection_and_wel);
    RUN_TEST(test_golden_core_header_is_read_from_flash);
#if defined(AEGIS_BOARD_B2M)
    RUN_TEST(test_b2m_wear_initialization_rejects_arbitrary_corruption);
    RUN_TEST(test_b2m_three_domain_quorum_truth_table);
    RUN_TEST(test_b2m_pin_profile);
    RUN_TEST(test_b2m_hal_maps_three_distinct_fram_devices);
#endif
#ifdef AEGIS_ENABLE_UART_DIAGNOSTICS
    RUN_TEST(test_uart_poll_budget_is_bounded);
#endif
#if defined(AEGIS_ENABLE_UART_DIAGNOSTICS) && !defined(AEGIS_ENABLE_UART_FAULT_INJECTION)
    RUN_TEST(test_uart_read_only_diagnostics_commands);
#endif
#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
    RUN_TEST(test_uart_app_record_and_fault_injection_commands);
#endif
    RUN_TEST(test_uart_na_and_golden_core);
    RUN_TEST(test_uart_fault_event_json_export);
    RUN_TEST(test_journal_wire_rejects_bad_version_and_marker);
    RUN_TEST(test_health_policy_allows_bounded_recovery_progress);
    RUN_TEST(test_dwt_cycle_counter_host_stub_is_safe);
    RUN_TEST(test_telemetry_on_change_and_heartbeat);
    printf("Summary: %d passed, %d failed\n", g_passed, g_failed);
    return (g_failed == 0) ? 0 : 1;
}
