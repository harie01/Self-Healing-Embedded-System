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

#define RCC_BASE        0x40021000UL
#define RCC_AHB2ENR     (*(volatile uint32_t *)(RCC_BASE + 0x4CUL))
#define RCC_APB1ENR1    (*(volatile uint32_t *)(RCC_BASE + 0x58UL))
#define RCC_APB2ENR     (*(volatile uint32_t *)(RCC_BASE + 0x60UL))
#define RCC_CSR         (*(volatile uint32_t *)(RCC_BASE + 0x94UL))

#define GPIOA_BASE      0x48000000UL
#define GPIOB_BASE      0x48000400UL
#define GPIO_MODER(b)   (*(volatile uint32_t *)((b) + 0x00UL))
#define GPIO_OSPEEDR(b) (*(volatile uint32_t *)((b) + 0x08UL))
#define GPIO_IDR(b)     (*(volatile uint32_t *)((b) + 0x10UL))
#define GPIO_BSRR(b)    (*(volatile uint32_t *)((b) + 0x18UL))
#define GPIO_AFRL(b)    (*(volatile uint32_t *)((b) + 0x20UL))
#define GPIO_AFRH(b)    (*(volatile uint32_t *)((b) + 0x24UL))

#define SPI1_BASE       0x40013000UL
#define SPI_CR1         (*(volatile uint32_t *)(SPI1_BASE + 0x00UL))
#define SPI_CR2         (*(volatile uint32_t *)(SPI1_BASE + 0x04UL))
#define SPI_SR          (*(volatile uint32_t *)(SPI1_BASE + 0x08UL))
#define SPI_DR8         (*(volatile uint8_t  *)(SPI1_BASE + 0x0CUL))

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

void SysTick_Handler(void) {
    s_tick_ms++;
}

static uint32_t port_base(uint8_t port) {
    return (port == BOARD_PORT_B) ? GPIOB_BASE : GPIOA_BASE;
}

static uint32_t hw_get_tick_ms(void *ctx) {
    (void)ctx;
    return s_tick_ms;
}

static void hw_delay_ms(void *ctx, uint32_t ms) {
    uint32_t start = hw_get_tick_ms(ctx);
    while ((hw_get_tick_ms(ctx) - start) < ms) {
        /* bounded wait on SysTick */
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

static hw_status_t hw_spi_transfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len) {
    size_t i;
    uint32_t start;

    for (i = 0U; i < len; i++) {
        uint8_t out_b = tx ? tx[i] : 0xFFU;
        start = hw_get_tick_ms(ctx);
        while ((SPI_SR & (1UL << 1)) == 0UL) { /* TXE */
            if ((hw_get_tick_ms(ctx) - start) >= SPI_BYTE_TIMEOUT_MS) {
                return HW_ERR_TIMEOUT;
            }
        }
        SPI_DR8 = out_b;
        start = hw_get_tick_ms(ctx);
        while ((SPI_SR & (1UL << 0)) == 0UL) { /* RXNE */
            if ((hw_get_tick_ms(ctx) - start) >= SPI_BYTE_TIMEOUT_MS) {
                return HW_ERR_TIMEOUT;
            }
        }
        {
            uint8_t in_b = SPI_DR8;
            if (rx) {
                rx[i] = in_b;
            }
        }
    }
    start = hw_get_tick_ms(ctx);
    while ((SPI_SR & (1UL << 7)) != 0UL) { /* BSY */
        if ((hw_get_tick_ms(ctx) - start) >= SPI_BYTE_TIMEOUT_MS) {
            return HW_ERR_TIMEOUT;
        }
    }
    return HW_OK;
}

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

static hw_status_t hw_adc_unimpl(void *ctx, uint16_t *out_raw) {
    (void)ctx;
    (void)out_raw;
    return HW_ERR_UNSUPPORTED;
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

    /* PA0/PA1/PA4 outputs; PA5/PA6/PA7 AF5 SPI1. UART pins are board-profile specific. */
#if defined(AEGIS_BOARD_NUCLEO_L432KC)
    /* Nucleo VCP: PA2 AF7 USART2_TX, PA15 AF3 USART2_RX (SB2/SB3 must be ON). */
    GPIO_MODER(GPIOA_BASE) &= ~((3UL << 0) | (3UL << 2) | (3UL << 8) |
                                (3UL << 10) | (3UL << 12) | (3UL << 14) |
                                (3UL << 4) | (3UL << 30));
    GPIO_MODER(GPIOA_BASE) |=  (1UL << 0) | (1UL << 2) | (1UL << 8) |
                               (2UL << 10) | (2UL << 12) | (2UL << 14) |
                               (2UL << 4) | (2UL << 30);
    /* 2 MHz SPI1 only needs low GPIO speed; slower edges reduce ringing/EMI on the shared memory bus. */
    GPIO_OSPEEDR(GPIOA_BASE) &= ~((3UL << 10) | (3UL << 12) | (3UL << 14));
    GPIO_AFRL(GPIOA_BASE) &= ~((0xFUL << 20) | (0xFUL << 24) | (0xFUL << 28) | (0xFUL << 8));
    GPIO_AFRL(GPIOA_BASE) |=  (5UL << 20) | (5UL << 24) | (5UL << 28) | (7UL << 8);
    GPIO_AFRH(GPIOA_BASE) &= ~(0xFUL << 28);
    GPIO_AFRH(GPIOA_BASE) |=  (3UL << 28);
#else
    /* Rev A: PA9/PA10 AF7 USART1 on the dedicated J2 UART header. */
    GPIO_MODER(GPIOA_BASE) &= ~((3UL << 0) | (3UL << 2) | (3UL << 8) |
                                (3UL << 10) | (3UL << 12) | (3UL << 14) |
                                (3UL << 18) | (3UL << 20));
    GPIO_MODER(GPIOA_BASE) |=  (1UL << 0) | (1UL << 2) | (1UL << 8) |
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

    /* SPI1: Master, fPCLK/2 = 2 MHz, SSM+SSI, Mode 0, 8-bit FRXTH */
    SPI_CR2 = (7UL << 8) | (1UL << 12);
    SPI_CR1 = (1UL << 2) | (1UL << 8) | (1UL << 9) |
              ((uint32_t)BOARD_SPI1_BR_BITS << 3) | (1UL << 6);

    /* Selected USART: 115200 baud @ 4 MHz MSI default. */
    USART_BRR = (s_sysclk_hz + 57600U) / 115200U;
    USART_CR1 = (1UL << 3) | (1UL << 2) | (1UL << 0);

    ops->ctx = NULL;
    ops->get_tick_ms = hw_get_tick_ms;
    ops->delay_ms = hw_delay_ms;
    ops->gpio_write = hw_gpio_write;
    ops->gpio_read = hw_gpio_read;
    ops->gpio_set_output = hw_gpio_set_output;
    ops->spi_transfer = hw_spi_transfer;
    ops->uart_write = hw_uart_write;
    ops->uart_read_byte = hw_uart_read_byte;
    ops->adc_read_temp_raw = hw_adc_unimpl;
    ops->adc_read_vrefint_raw = hw_adc_unimpl;
    ops->adc_read_shunt_mv = hw_shunt_unsupported;
    ops->iwdg_init = NULL;
    ops->iwdg_refresh = NULL;
    return HW_OK;
}

#else

hw_status_t stm32l432_board_init(aegis_hw_ops_t *ops) {
    (void)ops;
    return HW_ERR_UNSUPPORTED;
}

#endif
