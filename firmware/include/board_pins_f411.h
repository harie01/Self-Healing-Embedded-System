#ifndef AEGIS_BOARD_PINS_F411_H
#define AEGIS_BOARD_PINS_F411_H

/*
 * Legacy/experimental alternate board-configuration header:
 *   STM32F411CEU6 ("Black Pill", UFQFPN48, 512 KiB Flash, 128 KiB SRAM, Cortex-M4F).
 *
 * This header is not selected by the current NUCLEO firmware target. It is
 * compile-only reference data; no physical F411 board has been validated.
 */

#include <stdint.h>

#define BOARD_NAME_STR                "STM32F411CEU6-ALT"
#define BOARD_FLASH_TOTAL_BYTES       (512U * 1024U)
#define BOARD_SRAM_TOTAL_BYTES        (128U * 1024U)
#define BOARD_PORT_A                  0U
#define BOARD_PORT_B                  1U
#define BOARD_PORT_C                  2U

#define BOARD_PIN_FAULT_LED_PORT      BOARD_PORT_C
#define BOARD_PIN_FAULT_LED_BIT       13U /* Onboard PC13 active-low LED */
#define BOARD_PIN_RECOVERED_LED_PORT  BOARD_PORT_B
#define BOARD_PIN_RECOVERED_LED_BIT   12U

#define BOARD_PIN_NOR_CS_PORT         BOARD_PORT_A
#define BOARD_PIN_NOR_CS_BIT          4U  /* PA4 */
#define BOARD_PIN_SPI_SCK_PORT        BOARD_PORT_A
#define BOARD_PIN_SPI_SCK_BIT         5U  /* PA5 SPI1_SCK */
#define BOARD_PIN_SPI_MISO_PORT       BOARD_PORT_A
#define BOARD_PIN_SPI_MISO_BIT        6U  /* PA6 SPI1_MISO */
#define BOARD_PIN_SPI_MOSI_PORT       BOARD_PORT_A
#define BOARD_PIN_SPI_MOSI_BIT        7U  /* PA7 SPI1_MOSI */
#define BOARD_PIN_FRAM_CS_PORT        BOARD_PORT_B
#define BOARD_PIN_FRAM_CS_BIT         0U  /* PB0 */
#define BOARD_PIN_WDI_PORT            BOARD_PORT_B
#define BOARD_PIN_WDI_BIT             1U  /* PB1 */
#define BOARD_PIN_UART_TX_PORT        BOARD_PORT_A
#define BOARD_PIN_UART_TX_BIT         9U  /* PA9 USART1_TX */
#define BOARD_PIN_UART_RX_PORT        BOARD_PORT_A
#define BOARD_PIN_UART_RX_BIT         10U /* PA10 USART1_RX */

#define BOARD_VDD_NOMINAL_MV          3300U
#define BOARD_SUPERVISOR_OPEN_DRAIN_RESET 1U
#define BOARD_SUPERVISOR_TIMEOUT_MIN_MS  900U
#define BOARD_SUPERVISOR_TIMEOUT_TYP_MS  1600U
#define BOARD_SUPERVISOR_TIMEOUT_MAX_MS  2500U

#endif /* AEGIS_BOARD_PINS_F411_H */
