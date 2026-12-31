#include "stm32l432_hal_if.h"
#include "board_pins.h"

/*
 * Package B: STM32L432KCU6 safe startup, SysTick time base, bounded SPI/UART waits,
 * glitch-free GPIO latch init, and Hi-Z PB1/WDI during early startup.
 *
 * Register addresses per ST RM0394 Rev 5:
 *   - Reset SYSCLK: MSI 4 MHz (no PLL required for initial bring-up)
 *   - SysTick: configured from s_sysclk_hz before any timeout/delay
 *   - PB1 (WDI): left in Hi-Z input mode (MODER = 00) during early boot per
 *     TI TPS382x SLVS165O Rev O floating-input behavior; enabled explicitly by
 *     the health supervisor only after engine recovery succeeds.
 */

static uint32_t s_sysclk_hz = 4000000U;
static uint32_t s_reset_cause = 0U;

#if defined(__arm__) || defined(__thumb__)
static bool s_adc_ready = false;
#endif

uint32_t stm32l432_get_sysclk_hz(void) {
    return s_sysclk_hz;
}

uint32_t stm32l432_get_reset_cause(void) {
    return s_reset_cause;
}

#if defined(__arm__) || defined(__thumb__)

#define SYST_CSR        (*(volatile uint32_t *)0xE000E010UL)
#define SYST_RVR        (*(volatile uint32_t *)0xE000E014UL)
#define SYST_CVR        (*(volatile uint32_t *)0xE000E018UL)
#define COREDEBUG_DEMCR (*(volatile uint32_t *)0xE000EDFCUL)
#define DWT_CTRL        (*(volatile uint32_t *)0xE0001000UL)
#define DWT_CYCCNT      (*(volatile uint32_t *)0xE0001004UL)

bool stm32l432_cycle_counter_init(void) {
    /* Cortex-M4 DWT CYCCNT is a free-running 32-bit core-cycle counter. */
    if ((DWT_CTRL & (1UL << 25)) != 0UL) return false; /* NOCYCCNT */
    COREDEBUG_DEMCR |= (1UL << 24); /* TRCENA */
    DWT_CYCCNT = 0UL;
    DWT_CTRL |= 1UL; /* CYCCNTENA */
    return (DWT_CTRL & 1UL) != 0UL;
}

uint32_t stm32l432_cycle_count(void) {
    return ((DWT_CTRL & 1UL) != 0UL) ? DWT_CYCCNT : 0UL;
}

#define RCC_BASE        0x40021000UL
#define RCC_AHB2ENR     (*(volatile uint32_t *)(RCC_BASE + 0x4CUL))
#define RCC_APB1ENR1    (*(volatile uint32_t *)(RCC_BASE + 0x58UL))
#define RCC_APB2ENR     (*(volatile uint32_t *)(RCC_BASE + 0x60UL))
#define RCC_CSR         (*(volatile uint32_t *)(RCC_BASE + 0x94UL))

#define IWDG_BASE       0x40003000UL
#define IWDG_KR         (*(volatile uint32_t *)(IWDG_BASE + 0x00UL))
#define IWDG_PR         (*(volatile uint32_t *)(IWDG_BASE + 0x04UL))
#define IWDG_RLR        (*(volatile uint32_t *)(IWDG_BASE + 0x08UL))
#define IWDG_SR         (*(volatile uint32_t *)(IWDG_BASE + 0x0CUL))

#define ADC1_BASE       0x50040000UL
#define ADC_ISR         (*(volatile uint32_t *)(ADC1_BASE + 0x00UL))
#define ADC_CR          (*(volatile uint32_t *)(ADC1_BASE + 0x08UL))
#define ADC_CFGR        (*(volatile uint32_t *)(ADC1_BASE + 0x0CUL))
#define ADC_SMPR1       (*(volatile uint32_t *)(ADC1_BASE + 0x14UL))
#define ADC_SMPR2       (*(volatile uint32_t *)(ADC1_BASE + 0x18UL))
#define ADC_SQR1        (*(volatile uint32_t *)(ADC1_BASE + 0x30UL))
#define ADC_DR          (*(volatile uint32_t *)(ADC1_BASE + 0x40UL))
#define ADC_CCR         (*(volatile uint32_t *)(ADC1_BASE + 0x308UL))

#define GPIOA_BASE      0x48000000UL
#define GPIOB_BASE      0x48000400UL
#define GPIO_MODER(b)   (*(volatile uint32_t *)((b) + 0x00UL))
#define GPIO_OTYPER(b)   (*(volatile uint32_t *)((b) + 0x04UL))
#define GPIO_OSPEEDR(b) (*(volatile uint32_t *)((b) + 0x08UL))
#define GPIO_PUPDR(b)   (*(volatile uint32_t *)((b) + 0x0CUL))
#define GPIO_IDR(b)     (*(volatile uint32_t *)((b) + 0x10UL))
#define GPIO_BSRR(b)    (*(volatile uint32_t *)((b) + 0x18UL))
#define GPIO_AFRL(b)    (*(volatile uint32_t *)((b) + 0x20UL))
#define GPIO_AFRH(b)    (*(volatile uint32_t *)((b) + 0x24UL))

#define SPI1_BASE       0x40013000UL
#define SPI1_CR1        (*(volatile uint32_t *)(SPI1_BASE + 0x00UL))
#define SPI1_CR2        (*(volatile uint32_t *)(SPI1_BASE + 0x04UL))
#define SPI1_SR         (*(volatile uint32_t *)(SPI1_BASE + 0x08UL))
#define SPI1_DR8        (*(volatile uint8_t  *)(SPI1_BASE + 0x0CUL))
#define SPI3_BASE       0x40003C00UL
#define SPI3_CR1        (*(volatile uint32_t *)(SPI3_BASE + 0x00UL))
#define SPI3_CR2        (*(volatile uint32_t *)(SPI3_BASE + 0x04UL))
#define SPI3_SR         (*(volatile uint32_t *)(SPI3_BASE + 0x08UL))
#define SPI3_DR8        (*(volatile uint8_t  *)(SPI3_BASE + 0x0CUL))

#define I2C1_BASE       0x40005400UL
#define I2C1_CR1        (*(volatile uint32_t *)(I2C1_BASE + 0x00UL))
#define I2C1_CR2        (*(volatile uint32_t *)(I2C1_BASE + 0x04UL))
#define I2C1_TIMINGR    (*(volatile uint32_t *)(I2C1_BASE + 0x10UL))
#define I2C1_ISR        (*(volatile uint32_t *)(I2C1_BASE + 0x18UL))
#define I2C1_ICR        (*(volatile uint32_t *)(I2C1_BASE + 0x1CUL))
#define I2C1_RXDR       (*(volatile uint8_t  *)(I2C1_BASE + 0x24UL))
#define I2C1_TXDR       (*(volatile uint8_t  *)(I2C1_BASE + 0x28UL))

#if defined(AEGIS_BOARD_NUCLEO_L432KC)
/* NUCLEO-L432KC routes PA2/PA15 to the onboard ST-LINK VCP through SB2/SB3. */
#define USART_BASE      0x40004400UL /* USART2 */
#else
#define USART_BASE      0x40013800UL /* USART1 on custom Rev A */
#endif
#define USART_CR1       (*(volatile uint32_t *)(USART_BASE + 0x00UL))
#define USART_BRR       (*(volatile uint32_t *)(USART_BASE + 0x0CUL))
#define USART_ISR       (*(volatile uint32_t *)(USART_BASE + 0x1CUL))
#define USART_RDR       (*(volatile uint32_t *)(USART_BASE + 0x24UL))
#define USART_TDR       (*(volatile uint32_t *)(USART_BASE + 0x28UL))

#define SPI_BYTE_TIMEOUT_MS  10U

static volatile uint32_t s_tick_ms = 0U;
static volatile uint64_t s_tick_ms64 = 0ULL;

void SysTick_Handler(void) {
    s_tick_ms++;
    s_tick_ms64++;
}

static uint32_t port_base(uint8_t port) {
    return (port == BOARD_PORT_B) ? GPIOB_BASE : GPIOA_BASE;
}

static uint32_t hw_get_tick_ms(void *ctx) {
    (void)ctx;
    return s_tick_ms;
}

static uint64_t hw_get_time_us(void *ctx) {
    uint32_t primask;
    uint32_t current;
    uint32_t reload;
    uint64_t elapsed_ms;
    (void)ctx;

    /* Snapshot the epoch and SysTick phase atomically; preserve prior PRIMASK. */
    __asm volatile("mrs %0, primask" : "=r"(primask) :: "memory");
    __asm volatile("cpsid i" ::: "memory");
    elapsed_ms = s_tick_ms64;
    current = SYST_CVR;
    reload = SYST_RVR;
    if ((primask & 1U) == 0U) {
        __asm volatile("cpsie i" ::: "memory");
    }

    if (reload == 0U || current > reload) return elapsed_ms * 1000ULL;
    uint32_t sub_ms_us = ((reload - current) * 1000UL) / (reload + 1UL);
    if (sub_ms_us > 999U) sub_ms_us = 999U;
    return (elapsed_ms * 1000ULL) + (uint64_t)sub_ms_us;
}

static void hw_delay_ms(void *ctx, uint32_t ms) {
    uint32_t start = hw_get_tick_ms(ctx);
    while ((hw_get_tick_ms(ctx) - start) < ms) {
        /* SysTick wakes WFI every 1 ms; avoid burning cycles in delay paths. */
        __asm volatile("wfi" ::: "memory");
    }
}

static void hw_gpio_write(void *ctx, uint8_t port, uint8_t pin_bit, bool level) {
    uint32_t base = port_base(port);
    (void)ctx;
    if (level) {
        GPIO_BSRR(base) = (1UL << pin_bit);
    } else {
        GPIO_BSRR(base) = (1UL << (pin_bit + 16U));
    }
}

static bool hw_gpio_read(void *ctx, uint8_t port, uint8_t pin_bit) {
    (void)ctx;
    return (GPIO_IDR(port_base(port)) & (1UL << pin_bit)) != 0UL;
}

static void hw_gpio_set_output(void *ctx, uint8_t port, uint8_t pin_bit, bool is_output) {
    uint32_t base = port_base(port);
    uint32_t shift = (uint32_t)pin_bit * 2U;
    (void)ctx;
    GPIO_MODER(base) &= ~(3UL << shift);
    if (is_output) {
        GPIO_MODER(base) |= (1UL << shift);
    }
}

static hw_status_t hw_iwdg_init(void *ctx, uint32_t timeout_ms) {
    uint32_t start = hw_get_tick_ms(ctx);
    uint32_t reload;
    if (timeout_ms < 100U || timeout_ms > 32000U) return HW_ERR_INVALID;

    /* STM32L432 LSI is 29.5-34 kHz; IWDG uses LSI independently of SYSCLK.
     * PR=6 selects /256. At 400 ms nominal, RLR=49 gives ~376-434 ms. */
    RCC_CSR |= 1UL; /* LSION */
    while ((RCC_CSR & (1UL << 1)) == 0UL) {
        if ((hw_get_tick_ms(ctx) - start) >= 100U) return HW_ERR_TIMEOUT;
    }

    reload = ((timeout_ms * 32UL) + 255UL) / 256UL;
    if (reload == 0UL) reload = 1UL;
    if (reload > 4096UL) reload = 4096UL;
    reload -= 1UL;

    IWDG_KR = 0x5555UL;
    IWDG_PR = 6UL;
    IWDG_RLR = reload;
    start = hw_get_tick_ms(ctx);
    while ((IWDG_SR & 3UL) != 0UL) {
        if ((hw_get_tick_ms(ctx) - start) >= 100U) return HW_ERR_TIMEOUT;
    }
    IWDG_KR = 0xAAAAUL;
    IWDG_KR = 0xCCCCUL;
    return HW_OK;
}

static void hw_iwdg_refresh(void *ctx) {
    (void)ctx;
    IWDG_KR = 0xAAAAUL;
}

static hw_status_t hw_spi_transfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len) {
    size_t i;
    uint32_t start;

    for (i = 0U; i < len; i++) {
        uint8_t out_b = tx ? tx[i] : 0xFFU;
        start = hw_get_tick_ms(ctx);
        while ((SPI1_SR & (1UL << 1)) == 0UL) { /* TXE */
            if ((hw_get_tick_ms(ctx) - start) >= SPI_BYTE_TIMEOUT_MS) {
                return HW_ERR_TIMEOUT;
            }
        }
        SPI1_DR8 = out_b;
        start = hw_get_tick_ms(ctx);
        while ((SPI1_SR & (1UL << 0)) == 0UL) { /* RXNE */
            if ((hw_get_tick_ms(ctx) - start) >= SPI_BYTE_TIMEOUT_MS) {
                return HW_ERR_TIMEOUT;
            }
        }
        {
            uint8_t in_b = SPI1_DR8;
            if (rx) {
                rx[i] = in_b;
            }
        }
    }
    start = hw_get_tick_ms(ctx);
    while ((SPI1_SR & (1UL << 7)) != 0UL) { /* BSY */
        if ((hw_get_tick_ms(ctx) - start) >= SPI_BYTE_TIMEOUT_MS) {
            return HW_ERR_TIMEOUT;
        }
    }
    return HW_OK;
}

static hw_status_t hw_spi3_transfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len) {
    size_t i;
    uint32_t start;
    for (i = 0U; i < len; ++i) {
        uint8_t out_b = tx ? tx[i] : 0xFFU;
        start = hw_get_tick_ms(ctx);
        while ((SPI3_SR & (1UL << 1)) == 0UL) {
            if ((hw_get_tick_ms(ctx) - start) >= SPI_BYTE_TIMEOUT_MS) return HW_ERR_TIMEOUT;
        }
        SPI3_DR8 = out_b;
        start = hw_get_tick_ms(ctx);
        while ((SPI3_SR & (1UL << 0)) == 0UL) {
            if ((hw_get_tick_ms(ctx) - start) >= SPI_BYTE_TIMEOUT_MS) return HW_ERR_TIMEOUT;
        }
        uint8_t in_b = SPI3_DR8;
        if (rx != NULL) rx[i] = in_b;
    }
    start = hw_get_tick_ms(ctx);
    while ((SPI3_SR & (1UL << 7)) != 0UL) {
        if ((hw_get_tick_ms(ctx) - start) >= SPI_BYTE_TIMEOUT_MS) return HW_ERR_TIMEOUT;
    }
    return HW_OK;
}

#if defined(AEGIS_BOARD_B2M)
#define I2C_ISR_TXIS    (1UL << 1)
#define I2C_ISR_RXNE    (1UL << 2)
#define I2C_ISR_NACKF   (1UL << 4)
#define I2C_ISR_STOPF   (1UL << 5)
#define I2C_ISR_TC      (1UL << 6)
#define I2C_ISR_BERR    (1UL << 8)
#define I2C_ISR_ARLO    (1UL << 9)
#define I2C_ISR_OVR     (1UL << 10)
#define I2C_ISR_BUSY    (1UL << 15)
#define I2C_CR2_START   (1UL << 13)
#define I2C_CR2_STOP    (1UL << 14)
#define I2C_CR2_RD_WRN  (1UL << 10)
#define I2C_CR2_AUTOEND (1UL << 25)

static hw_status_t i2c_check_error(void) {
    uint32_t isr = I2C1_ISR;
    uint32_t clear = 0U;
    if ((isr & I2C_ISR_NACKF) != 0UL) clear |= (1UL << 4);
    if ((isr & I2C_ISR_BERR) != 0UL) clear |= (1UL << 8);
    if ((isr & I2C_ISR_ARLO) != 0UL) clear |= (1UL << 9);
    if ((isr & I2C_ISR_OVR) != 0UL) clear |= (1UL << 10);
    if (clear != 0U) I2C1_ICR = clear;
    if ((isr & I2C_ISR_NACKF) != 0UL ||
        (isr & I2C_ISR_BERR) != 0UL ||
        (isr & I2C_ISR_ARLO) != 0UL ||
        (isr & I2C_ISR_OVR) != 0UL) return HW_ERR_BUS;
    return HW_OK;
}

static hw_status_t i2c_wait_flag(void *ctx, uint32_t flag, uint32_t timeout_ms) {
    uint32_t start = hw_get_tick_ms(ctx);
    for (;;) {
        hw_status_t err = i2c_check_error();
        if (err != HW_OK) return err;
        if ((I2C1_ISR & flag) != 0UL) return HW_OK;
        if ((hw_get_tick_ms(ctx) - start) >= timeout_ms) return HW_ERR_TIMEOUT;
    }
}

static void i2c_request_stop(void) {
    if ((I2C1_ISR & I2C_ISR_BUSY) != 0UL) {
        I2C1_CR2 |= I2C_CR2_STOP;
    }
    I2C1_ICR = (1UL << 5) | (1UL << 4);
}

static hw_status_t hw_i2c_transfer(void *ctx, uint8_t address_7bit,
                                    const uint8_t *tx, size_t tx_len,
                                    uint8_t *rx, size_t rx_len, uint32_t timeout_ms) {
    if (address_7bit > 0x7FU || (tx_len == 0U && rx_len == 0U) ||
        (tx_len != 0U && tx == NULL) || (rx_len != 0U && rx == NULL) ||
        tx_len > 255U || rx_len > 255U || timeout_ms == 0U) return HW_ERR_INVALID;

    uint32_t start = hw_get_tick_ms(ctx);
    while ((I2C1_ISR & I2C_ISR_BUSY) != 0UL) {
        if ((hw_get_tick_ms(ctx) - start) >= timeout_ms) return HW_ERR_TIMEOUT;
    }

    if (tx_len != 0U) {
        uint32_t cr2 = ((uint32_t)address_7bit << 1U) |
                       ((uint32_t)tx_len << 16U) | I2C_CR2_START;
        if (rx_len == 0U) cr2 |= I2C_CR2_AUTOEND;
        I2C1_CR2 = cr2;
        for (size_t i = 0U; i < tx_len; ++i) {
            hw_status_t st = i2c_wait_flag(ctx, I2C_ISR_TXIS, timeout_ms);
            if (st != HW_OK) {
                i2c_request_stop();
                return st;
            }
            I2C1_TXDR = tx[i];
        }
        if (rx_len != 0U) {
            hw_status_t st = i2c_wait_flag(ctx, I2C_ISR_TC, timeout_ms);
            if (st != HW_OK) {
                i2c_request_stop();
                return st;
            }
        } else {
            hw_status_t st = i2c_wait_flag(ctx, I2C_ISR_STOPF, timeout_ms);
            if (st != HW_OK) {
                i2c_request_stop();
                return st;
            }
            I2C1_ICR = (1UL << 5);
            return HW_OK;
        }
    }

    if (rx_len != 0U) {
        I2C1_CR2 = ((uint32_t)address_7bit << 1U) |
                   I2C_CR2_RD_WRN | ((uint32_t)rx_len << 16U) |
                   I2C_CR2_AUTOEND | I2C_CR2_START;
        for (size_t i = 0U; i < rx_len; ++i) {
            hw_status_t st = i2c_wait_flag(ctx, I2C_ISR_RXNE, timeout_ms);
            if (st != HW_OK) {
                i2c_request_stop();
                return st;
            }
            rx[i] = I2C1_RXDR;
        }
        hw_status_t st = i2c_wait_flag(ctx, I2C_ISR_STOPF, timeout_ms);
        if (st != HW_OK) {
            i2c_request_stop();
            return st;
        }
        I2C1_ICR = (1UL << 5);
    }
    return HW_OK;
}

#endif /* AEGIS_BOARD_B2M */

static hw_status_t hw_uart_write(void *ctx, const uint8_t *data, size_t len, uint32_t timeout_ms) {
    size_t i;
    uint32_t start = hw_get_tick_ms(ctx);
    for (i = 0U; i < len; i++) {
        while ((USART_ISR & (1UL << 7)) == 0UL) { /* TXE */
            if ((hw_get_tick_ms(ctx) - start) >= timeout_ms) {
                return HW_ERR_TIMEOUT;
            }
        }
        USART_TDR = data[i];
    }
    while ((USART_ISR & (1UL << 6)) == 0UL) { /* TC */
        if ((hw_get_tick_ms(ctx) - start) >= timeout_ms) {
            return HW_ERR_TIMEOUT;
        }
    }
    return HW_OK;
}

static int hw_uart_read_byte(void *ctx, uint8_t *out_byte) {
    (void)ctx;
    if ((USART_ISR & (1UL << 5)) != 0UL) { /* RXNE */
        *out_byte = (uint8_t)(USART_RDR & 0xFFU);
        return 1;
    }
    return 0;
}

static __attribute__((noinline, noclone)) hw_status_t hw_adc_init(void *ctx) {
    uint32_t start;
    if (s_adc_ready) return HW_OK;

    RCC_AHB2ENR |= (1UL << 13); /* ADCEN */
    (void)RCC_AHB2ENR;

    /* Enable the ADC regulator, then perform single-ended calibration. */
    ADC_CR &= ~1UL; /* ADEN=0 */
    ADC_CR = (ADC_CR & ~(3UL << 28)) | (1UL << 28); /* ADVREGEN=01 */
    hw_delay_ms(ctx, 1U); /* comfortably exceeds tADCVREG_STUP */

    ADC_CR |= (1UL << 31); /* ADCAL, single-ended (ADCALDIF=0) */
    start = hw_get_tick_ms(ctx);
    while ((ADC_CR & (1UL << 31)) != 0UL) {
        if ((hw_get_tick_ms(ctx) - start) >= 20U) return HW_ERR_TIMEOUT;
    }

    /* HCLK/1 is valid because AHB prescaler is 1. Enable VREFINT and TS. */
    ADC_CCR = (ADC_CCR & ~(3UL << 16)) |
              (1UL << 16) | (1UL << 22) | (1UL << 23);
    ADC_SMPR1 = (ADC_SMPR1 & ~7UL) | 7UL; /* channel 0 VREFINT: 640.5 cycles */
    ADC_SMPR2 = (ADC_SMPR2 & ~(7UL << 21)) | (7UL << 21); /* channel 17 TS */
    ADC_CFGR = 0UL; /* 12-bit, right aligned, single conversion */

    ADC_CR |= 1UL; /* ADEN */
    start = hw_get_tick_ms(ctx);
    while ((ADC_ISR & 1UL) == 0UL) { /* ADRDY */
        if ((hw_get_tick_ms(ctx) - start) >= 20U) return HW_ERR_TIMEOUT;
    }
    hw_delay_ms(ctx, 1U); /* internal sources settle */
    s_adc_ready = true;
    return HW_OK;
}

static __attribute__((noinline, noclone)) hw_status_t hw_adc_read_channel(void *ctx, uint8_t channel, uint16_t *out_raw) {
    uint32_t start;
    hw_status_t status;
    if (out_raw == NULL || (channel != 0U && channel != 17U)) return HW_ERR_INVALID;
    status = hw_adc_init(ctx);
    if (status != HW_OK) return status;

    ADC_SQR1 = ((uint32_t)channel << 6); /* one regular conversion, SQ1=channel */
    ADC_ISR = (1UL << 2) | (1UL << 4); /* clear stale EOC/OVR */
    ADC_CR |= (1UL << 2); /* ADSTART */
    start = hw_get_tick_ms(ctx);
    while ((ADC_ISR & (1UL << 2)) == 0UL) { /* EOC */
        if ((hw_get_tick_ms(ctx) - start) >= 20U) return HW_ERR_TIMEOUT;
    }
    *out_raw = (uint16_t)(ADC_DR & 0x0FFFUL);
    return HW_OK;
}

static hw_status_t hw_adc_read_vrefint(void *ctx, uint16_t *out_raw) {
    return hw_adc_read_channel(ctx, 0U, out_raw); /* ADC1_INP0 */
}

static hw_status_t hw_adc_read_temp(void *ctx, uint16_t *out_raw) {
    return hw_adc_read_channel(ctx, 17U, out_raw); /* internal temperature sensor */
}

static hw_status_t hw_shunt_unsupported(void *ctx, int32_t *out_mv) {
    (void)ctx;
    (void)out_mv;
    return HW_ERR_UNSUPPORTED; /* Rev A has bare R14 shunt with no onboard CSA */
}

hw_status_t stm32l432_board_init(aegis_hw_ops_t *ops) {
    if (!ops) {
        return HW_ERR_INVALID;
    }

    /* Capture reset flags before clearing */
    s_reset_cause = (RCC_CSR >> 24U) & 0xFFU;
    RCC_CSR |= (1UL << 23); /* RMVF */

    /* Configure SysTick for 1 ms interrupts from MSI 4 MHz reset clock */
    s_tick_ms = 0U;
    SYST_RVR = (s_sysclk_hz / 1000U) - 1U;
    SYST_CVR = 0U;
    SYST_CSR = (1UL << 2) | (1UL << 1) | (1UL << 0); /* CLKSOURCE | TICKINT | ENABLE */

    /* Enable GPIOA, GPIOB clocks */
    RCC_AHB2ENR |= (1UL << 0) | (1UL << 1);
    /* Enable SPI1 and the selected UART peripheral clock. */
    RCC_APB2ENR |= (1UL << 12);
#if defined(AEGIS_BOARD_B2M)
    RCC_APB1ENR1 |= (1UL << 15) | (1UL << 21); /* SPI3EN + I2C1EN */
#endif
#if defined(AEGIS_BOARD_NUCLEO_L432KC)
    RCC_APB1ENR1 |= (1UL << 17); /* USART2EN */
#else
    RCC_APB2ENR |= (1UL << 14);  /* USART1EN */
#endif

    /* Pre-load output latches HIGH (deassert active-low CS and LEDs) BEFORE enabling outputs */
    hw_gpio_write(NULL, BOARD_PORT_A, BOARD_PIN_NOR_CS_BIT, true);
    hw_gpio_write(NULL, BOARD_PORT_A, BOARD_PIN_FAULT_LED_BIT, true);
    hw_gpio_write(NULL, BOARD_PORT_A, BOARD_PIN_RECOVERED_LED_BIT, true);
    hw_gpio_write(NULL, BOARD_PORT_B, BOARD_PIN_FRAM_CS_BIT, true);
#if defined(AEGIS_BOARD_B2M)
    hw_gpio_write(NULL, BOARD_PORT_A, 8U, true); /* SPI1 FRAM CS on PA8 */
#endif

    /* PA0/PA1/PA4 outputs; SPI pins depend on the selected carrier revision. */
#if defined(AEGIS_BOARD_B2M)
    GPIO_MODER(GPIOA_BASE) &= ~((3UL << 0) | (3UL << 2) | (3UL << 8) |
                                (3UL << 10) | (3UL << 12) | (3UL << 14) |
                                (3UL << 16) | (3UL << 30));
    GPIO_MODER(GPIOA_BASE) |=  (1UL << 0) | (1UL << 2) | (1UL << 8) | (2UL << 4) |
                               (2UL << 10) | (2UL << 12) | (2UL << 14) |
                               (1UL << 16) | (2UL << 30);
    GPIO_OSPEEDR(GPIOA_BASE) &= ~((3UL << 10) | (3UL << 12) | (3UL << 14));
    GPIO_AFRL(GPIOA_BASE) &= ~((0xFUL << 20) | (0xFUL << 24) | (0xFUL << 28) | (0xFUL << 8));
    GPIO_AFRL(GPIOA_BASE) |= (7UL << 8) | (5UL << 20) | (5UL << 24) | (5UL << 28);
    GPIO_AFRH(GPIOA_BASE) &= ~(0xFUL << 28);
    GPIO_AFRH(GPIOA_BASE) |= (3UL << 28);

    /* SPI3 FRAM0: PB3/PB4/PB5 AF6; I2C1 FRAM2: PB6/PB7 AF4 open-drain. */
    GPIO_MODER(GPIOB_BASE) &= ~((3UL << 6) | (3UL << 8) | (3UL << 10) |
                                (3UL << 12) | (3UL << 14));
    GPIO_MODER(GPIOB_BASE) |=  (2UL << 6) | (2UL << 8) | (2UL << 10) |
                               (2UL << 12) | (2UL << 14);
    GPIO_OTYPER(GPIOB_BASE) |= (1UL << 6) | (1UL << 7);
    GPIO_PUPDR(GPIOB_BASE) &= ~((3UL << 12) | (3UL << 14));
    GPIO_OSPEEDR(GPIOB_BASE) &= ~((3UL << 6) | (3UL << 8) | (3UL << 10) |
                                  (3UL << 12) | (3UL << 14));
    GPIO_AFRL(GPIOB_BASE) &= ~((0xFUL << 12) | (0xFUL << 16) | (0xFUL << 20) |
                               (0xFUL << 24) | (0xFUL << 28));
    GPIO_AFRL(GPIOB_BASE) |= (6UL << 12) | (6UL << 16) | (6UL << 20) |
                             (4UL << 24) | (4UL << 28);
#elif defined(AEGIS_BOARD_NUCLEO_L432KC)
    /* Nucleo VCP: PA2 AF7 USART2_TX, PA15 AF3 USART2_RX (SB2/SB3 must be ON).
     * PA5/PA6/PA7 remain inputs; SPI1 is routed through PB3/PB4/PB5. */
    GPIO_MODER(GPIOA_BASE) &= ~((3UL << 0) | (3UL << 2) | (3UL << 8) |
                                (3UL << 10) | (3UL << 12) | (3UL << 14) |
                                (3UL << 4) | (3UL << 30));
    GPIO_MODER(GPIOA_BASE) |=  (1UL << 0) | (1UL << 2) | (1UL << 8) |
                               (2UL << 4) | (2UL << 30);
    GPIO_AFRL(GPIOA_BASE) &= ~((0xFUL << 20) | (0xFUL << 24) | (0xFUL << 28) | (0xFUL << 8));
    GPIO_AFRL(GPIOA_BASE) |=  (7UL << 8);
    GPIO_AFRH(GPIOA_BASE) &= ~(0xFUL << 28);
    GPIO_AFRH(GPIOA_BASE) |=  (3UL << 28);

    /* PB3=SCK, PB4=MISO, PB5=MOSI (AF5); PB3 shares LD3 via SB15. */
    GPIO_MODER(GPIOB_BASE) &= ~((3UL << 6) | (3UL << 8) | (3UL << 10));
    GPIO_MODER(GPIOB_BASE) |=  ((2UL << 6) | (2UL << 8) | (2UL << 10));
    GPIO_OSPEEDR(GPIOB_BASE) &= ~((3UL << 6) | (3UL << 8) | (3UL << 10));
    GPIO_AFRL(GPIOB_BASE) &= ~((0xFUL << 12) | (0xFUL << 16) | (0xFUL << 20));
    GPIO_AFRL(GPIOB_BASE) |=  ((5UL << 12) | (5UL << 16) | (5UL << 20));
#else
    /* Rev A: PA9/PA10 AF7 USART1 on the dedicated J2 UART header. */
    GPIO_MODER(GPIOA_BASE) &= ~((3UL << 0) | (3UL << 2) | (3UL << 8) |
                                (3UL << 10) | (3UL << 12) | (3UL << 14) |
                                (3UL << 18) | (3UL << 20));
    GPIO_MODER(GPIOA_BASE) |=  (1UL << 0) | (1UL << 2) | (1UL << 8) | (2UL << 4) |
                               (2UL << 10) | (2UL << 12) | (2UL << 14) |
                               (2UL << 18) | (2UL << 20);
    /* 2 MHz SPI1 only needs low GPIO speed; slower edges reduce ringing/EMI on the shared memory bus. */
    GPIO_OSPEEDR(GPIOA_BASE) &= ~((3UL << 10) | (3UL << 12) | (3UL << 14));
    GPIO_AFRL(GPIOA_BASE) &= ~((0xFUL << 20) | (0xFUL << 24) | (0xFUL << 28));
    GPIO_AFRL(GPIOA_BASE) |=  (5UL << 20) | (5UL << 24) | (5UL << 28);
    GPIO_AFRH(GPIOA_BASE) &= ~((0xFUL << 4) | (0xFUL << 8));
    GPIO_AFRH(GPIOA_BASE) |=  (7UL << 4) | (7UL << 8);
#endif

    /* PB0 (FRAM_CS) output; PB1 (WDI) intentionally LEFT HIGH-IMPEDANCE (MODER = 00) */
    GPIO_MODER(GPIOB_BASE) &= ~((3UL << 0) | (3UL << 2));
    GPIO_MODER(GPIOB_BASE) |=  (1UL << 0);

    /* SPI1: master, mode 0, 8-bit, 2 MHz at the 4 MHz reset clock. */
    SPI1_CR2 = (7UL << 8) | (1UL << 12);
    SPI1_CR1 = (1UL << 2) | (1UL << 8) | (1UL << 9) |
               ((uint32_t)BOARD_SPI1_BR_BITS << 3) | (1UL << 6);
#if defined(AEGIS_BOARD_B2M)
    /* SPI3 is an independent FRAM bus. PB3 uses AF6, not SPI1 AF5. */
    SPI3_CR2 = (7UL << 8) | (1UL << 12);
    SPI3_CR1 = (1UL << 2) | (1UL << 8) | (1UL << 9) |
               ((uint32_t)BOARD_SPI3_BR_BITS << 3) | (1UL << 6);
    /* I2C1 standard-mode 100 kHz timing for 4 MHz I2CCLK; external 4.7k pull-ups. */
    I2C1_CR1 &= ~1UL;
    I2C1_TIMINGR = BOARD_I2C1_TIMINGR;
    I2C1_CR1 = 1UL; /* PE=1; analog filter enabled, digital filter disabled */
#endif

    /* Selected USART: 115200 baud @ 4 MHz MSI default. */
    USART_BRR = (s_sysclk_hz + 57600U) / 115200U;
    USART_CR1 = (1UL << 3) | (1UL << 2) | (1UL << 0);

    ops->ctx = NULL;
    ops->get_tick_ms = hw_get_tick_ms;
    ops->get_time_us = hw_get_time_us;
    ops->delay_ms = hw_delay_ms;
    ops->gpio_write = hw_gpio_write;
    ops->gpio_read = hw_gpio_read;
    ops->gpio_set_output = hw_gpio_set_output;
    ops->spi_transfer = hw_spi_transfer;
    ops->spi3_transfer = hw_spi3_transfer;
#if defined(AEGIS_BOARD_B2M)
    ops->i2c_transfer = hw_i2c_transfer;
#else
    ops->i2c_transfer = NULL;
#endif
    ops->uart_write = hw_uart_write;
    ops->uart_read_byte = hw_uart_read_byte;
    ops->adc_read_temp_raw = hw_adc_read_temp;
    ops->adc_read_vrefint_raw = hw_adc_read_vrefint;
    ops->adc_read_shunt_mv = hw_shunt_unsupported;
    ops->iwdg_init = hw_iwdg_init;
    ops->iwdg_refresh = hw_iwdg_refresh;
    return HW_OK;
}

#else

bool stm32l432_cycle_counter_init(void) {
    return false;
}

uint32_t stm32l432_cycle_count(void) {
    return 0U;
}

hw_status_t stm32l432_board_init(aegis_hw_ops_t *ops) {
    (void)ops;
    return HW_ERR_UNSUPPORTED;
}

#endif
