#ifndef AEGIS_STM32L432_HAL_IF_H
#define AEGIS_STM32L432_HAL_IF_H

/*
 * Portable hardware abstraction interface for STM32L432KCU6 peripherals.
 * Implementations:
 *   - Bare-metal STM32L432 driver backend (system_stm32l432.c, compiled on ARM target)
 *   - Host mock backend (firmware/tests/test_firmware_drivers.c, compiled on host)
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef enum {
    HW_OK = 0,
    HW_ERR_TIMEOUT = -1,
    HW_ERR_INVALID = -2,
    HW_ERR_BUS = -3,
    HW_ERR_UNSUPPORTED = -4
} hw_status_t;

typedef struct aegis_hw_ops {
    void *ctx;

    /* Monotonic millisecond tick & delay */
    uint32_t (*get_tick_ms)(void *ctx);
    uint64_t (*get_time_us)(void *ctx); /* Monotonic 64-bit SysTick-derived microsecond clock */
    void (*delay_ms)(void *ctx, uint32_t ms);

    /* GPIO */
    void (*gpio_write)(void *ctx, uint8_t port, uint8_t pin_bit, bool level);
    bool (*gpio_read)(void *ctx, uint8_t port, uint8_t pin_bit);
    void (*gpio_set_output)(void *ctx, uint8_t port, uint8_t pin_bit, bool is_output); /* optional: Hi-Z vs output */

    /* SPI1 and SPI3 full-duplex transfers (mode 0, MSB first). SPI3 is optional. */
    hw_status_t (*spi_transfer)(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len);
    hw_status_t (*spi3_transfer)(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len);

    /* Bounded I2C controller transaction: optional tx phase, repeated-start rx phase. */
    hw_status_t (*i2c_transfer)(void *ctx, uint8_t address_7bit,
                                const uint8_t *tx, size_t tx_len,
                                uint8_t *rx, size_t rx_len, uint32_t timeout_ms);

    /* USART1 diagnostics */
    hw_status_t (*uart_write)(void *ctx, const uint8_t *data, size_t len, uint32_t timeout_ms);
    int (*uart_read_byte)(void *ctx, uint8_t *out_byte); /* returns 1 if byte read, 0 if empty */

    /* Internal STM32 ADC channels (millivolts or raw 12-bit code) */
    hw_status_t (*adc_read_temp_raw)(void *ctx, uint16_t *out_raw);
    hw_status_t (*adc_read_vrefint_raw)(void *ctx, uint16_t *out_raw);
    hw_status_t (*adc_read_shunt_mv)(void *ctx, int32_t *out_mv); /* HW_ERR_UNSUPPORTED on Rev A bare shunt */

    /* STM32 internal independent watchdog (IWDG) */
    hw_status_t (*iwdg_init)(void *ctx, uint32_t timeout_ms);
    void (*iwdg_refresh)(void *ctx);
} aegis_hw_ops_t;

/* F-01: STM32L432KC clock, SysTick, GPIO, SPI1, and USART1 bring-up */
hw_status_t stm32l432_board_init(aegis_hw_ops_t *ops);
uint32_t    stm32l432_get_sysclk_hz(void);
uint32_t    stm32l432_get_reset_cause(void);
bool        stm32l432_cycle_counter_init(void);
uint32_t    stm32l432_cycle_count(void);

#endif /* AEGIS_STM32L432_HAL_IF_H */
