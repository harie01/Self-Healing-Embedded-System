#ifndef AEGIS_BOARD_PINS_H
#define AEGIS_BOARD_PINS_H

/*
 * Single source of truth for AegisMem Rev A STM32L432KCU6 (UFQFPN32) pin assignments.
 * Cross-checked automatically by hardware/tools/check_pin_map.py against
 * hardware/kicad/aegismem-rev-a/pin-map.csv and aegismem-rev-a.xml.
 *
 * Do NOT modify pin assignments without updating the schematic and re-running check_pin_map.py.
 */

#include <stdint.h>

/* Port identifiers for portable HAL */
#define BOARD_PORT_A                  0U
#define BOARD_PORT_B                  1U
#define BOARD_PORT_H                  7U

/* Status LEDs (active-low sink via R11/R12 = 1k) */
#define BOARD_PIN_FAULT_LED_NUM       6U   /* U1 pin 6  = PA0, net FAULT_LED_N */
#define BOARD_PIN_FAULT_LED_PORT      BOARD_PORT_A
#define BOARD_PIN_FAULT_LED_BIT       0U

#define BOARD_PIN_RECOVERED_LED_NUM   7U   /* U1 pin 7  = PA1, net RECOVERED_LED_N */
#define BOARD_PIN_RECOVERED_LED_PORT  BOARD_PORT_A
#define BOARD_PIN_RECOVERED_LED_BIT   1U

/* Shared SPI1 bus to U2 (W25Q16JV NOR) and U3 (MB85RS64V FRAM) */
#define BOARD_PIN_NOR_CS_NUM          10U  /* U1 pin 10 = PA4, net NOR_CS_MCU (via J4) */
#define BOARD_PIN_NOR_CS_PORT         BOARD_PORT_A
#define BOARD_PIN_NOR_CS_BIT          4U

#define BOARD_PIN_SPI_SCK_NUM         11U  /* U1 pin 11 = PA5, SPI1_SCK */
#define BOARD_PIN_SPI_SCK_PORT        BOARD_PORT_A
#define BOARD_PIN_SPI_SCK_BIT         5U

#define BOARD_PIN_SPI_MISO_NUM        12U  /* U1 pin 12 = PA6, SPI1_MISO */
#define BOARD_PIN_SPI_MISO_PORT       BOARD_PORT_A
#define BOARD_PIN_SPI_MISO_BIT        6U

#define BOARD_PIN_SPI_MOSI_NUM        13U  /* U1 pin 13 = PA7, SPI1_MOSI */
#define BOARD_PIN_SPI_MOSI_PORT       BOARD_PORT_A
#define BOARD_PIN_SPI_MOSI_BIT        7U

/* Shared NOR/FRAM SPI1 profile: 4 MHz MSI PCLK / 2 = 2 MHz SCK. */
#define BOARD_SPI1_BR_BITS             0U
#define BOARD_SPI1_SCK_HZ              2000000U

#define BOARD_PIN_FRAM_CS_NUM         14U  /* U1 pin 14 = PB0, net FRAM_CS_MCU (via J5) */
#define BOARD_PIN_FRAM_CS_PORT        BOARD_PORT_B
#define BOARD_PIN_FRAM_CS_BIT         0U

/* External supervisor WDI input: TPS3823 on Rev A, TPS3828 on Nucleo. */
#define BOARD_PIN_WDI_NUM             15U  /* U1 pin 15 = PB1, net WDI */
#define BOARD_PIN_WDI_PORT            BOARD_PORT_B
#define BOARD_PIN_WDI_BIT             1U

/* UART transport: Rev A header uses USART1; Nucleo profile uses onboard ST-LINK VCP. */
/* Package pin numbers remain the Rev A schematic-parity reference. */
#define BOARD_PIN_UART_TX_NUM         19U  /* Rev A U1 pin 19 = PA9 */
#define BOARD_PIN_UART_RX_NUM         20U  /* Rev A U1 pin 20 = PA10 */
#define BOARD_PIN_UART_TX_PORT        BOARD_PORT_A
#define BOARD_PIN_UART_RX_PORT        BOARD_PORT_A
#if defined(AEGIS_BOARD_NUCLEO_L432KC)
#define BOARD_UART_INSTANCE           2U
#define BOARD_NUCLEO_UART_TX_NUM      8U   /* STM32 PA2, ST-LINK VCP TX via SB2 */
#define BOARD_NUCLEO_UART_RX_NUM      26U  /* STM32 PA15, ST-LINK VCP RX via SB3 */
#define BOARD_PIN_UART_TX_BIT         2U
#define BOARD_PIN_UART_RX_BIT         15U
#else
#define BOARD_UART_INSTANCE           1U
#define BOARD_PIN_UART_TX_BIT         9U
#define BOARD_PIN_UART_RX_BIT         10U
#endif

/* Debug & boot control (J1 SWD header) */
#define BOARD_PIN_SWDIO_NUM           23U  /* U1 pin 23 = PA13, SWDIO */
#define BOARD_PIN_SWCLK_NUM           24U  /* U1 pin 24 = PA14, SWCLK */
#define BOARD_PIN_NRST_NUM            4U   /* U1 pin 4  = NRST, RESET_N */
#define BOARD_PIN_BOOT0_NUM           31U  /* U1 pin 31 = PH3/BOOT0, 10k pull-down */

/* Board passive constants from Rev A BOM */
#define BOARD_VDD_NOMINAL_MV          3300U
#define BOARD_SHUNT_MILLIOHM          100U   /* R14 = 0.1 ohm 1% 1206 */
#define BOARD_EXTERNAL_WATCHDOG_TIMEOUT_MIN_MS  900U
#define BOARD_EXTERNAL_WATCHDOG_TIMEOUT_MS      1600U /* Nominal TPS3823/TPS3828 timeout */
#define BOARD_EXTERNAL_WATCHDOG_TIMEOUT_MAX_MS  2500U
#define BOARD_EXTERNAL_RESET_DELAY_MIN_MS       120U
#define BOARD_EXTERNAL_RESET_DELAY_MS            200U /* Nominal TPS3823/TPS3828 reset delay */
#define BOARD_EXTERNAL_RESET_DELAY_MAX_MS       300U

#endif /* AEGIS_BOARD_PINS_H */
