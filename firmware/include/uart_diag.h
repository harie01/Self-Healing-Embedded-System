#ifndef AEGIS_UART_DIAG_H
#define AEGIS_UART_DIAG_H

/*
 * Package G: USART1 (PA9 TX / PA10 RX) diagnostics console & telemetry framing.
 * Never prints fabricated fallback measurements; invalid values are emitted as "NA".
 */

#include "stm32l432_hal_if.h"
#include "aegismem_engine.h"
#include "aegismem_phys_hal.h"

hw_status_t uart_diag_print(const aegis_hw_ops_t *hw, const char *str);
hw_status_t uart_diag_print_hex32(const aegis_hw_ops_t *hw, const char *prefix, uint32_t val);
hw_status_t uart_diag_print_fault_event(const aegis_hw_ops_t *hw, const aegis_fault_event_t *event);
hw_status_t uart_diag_print_fault_event_json(const aegis_hw_ops_t *hw, const aegis_fault_event_t *event);
typedef struct {
    uint8_t last_state[12];
    uint8_t heartbeat_cycles;
    bool initialized;
} aegis_telemetry_policy_t;

/* Send immediately when the status payload changes; otherwise emit a 1 s heartbeat. */
bool uart_diag_telemetry_due(aegis_telemetry_policy_t *policy,
                             const aegis_telemetry_pkt_t *pkt);
hw_status_t uart_diag_send_telemetry(const aegis_hw_ops_t *hw, const aegis_telemetry_pkt_t *pkt);
hw_status_t uart_diag_poll_command(const aegis_hw_ops_t *hw, aegis_engine_t *eng,
                                    aegis_phys_hal_t *phal);
hw_status_t uart_diag_print_status_banner(const aegis_hw_ops_t *hw,
                                          const uint8_t nor_id[3],
                                          const uint8_t fram_id[4],
                                          bool env_valid,
                                          int32_t temp_deci_c,
                                          uint32_t vdd_mv,
                                          uint32_t reset_cause);

#endif /* AEGIS_UART_DIAG_H */
